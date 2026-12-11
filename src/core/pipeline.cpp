#include "core/pipeline.hpp"

#include "core/blocking_queue.hpp"
#include "core/result_queue.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <limits>
#include <thread>
#include <utility>

namespace lab2 {

namespace {

struct QueuedTask {
    std::uint64_t seq_id = 0;
    std::unique_ptr<ConsumableObject> task;
};

struct PipelineGuard {
    BlockingQueue<QueuedTask>& input;
    ResultQueue<TaskOutcome>& results;
    std::thread& producer;
    std::vector<std::thread>& workers;
    bool joined = false;

    ~PipelineGuard() {
        if (!joined) {
            input.close();
            results.abort();
            join_all();
        }
    }

    void join_all() {
        if (joined) {
            return;
        }
        if (producer.joinable()) {
            producer.join();
        }
        for (auto& worker : workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        joined = true;
    }
};

class QueueSubmitter final : public TaskSubmitter {
public:
    QueueSubmitter(BlockingQueue<QueuedTask>& input_queue,
                   ResultQueue<TaskOutcome>& result_queue,
                   TraceLogger* logger)
        : input_queue_(input_queue),
          result_queue_(result_queue),
          logger_(logger) {}

    bool submit(std::unique_ptr<ConsumableObject> task) override {
        if (!task) {
            return false;
        }
        const std::uint64_t seq = next_seq_;
        const std::string desc = (logger_ && logger_->enabled()) ? task->description() : std::string{};
        result_queue_.register_task();

        QueuedTask item;
        item.seq_id = seq;
        item.task = std::move(task);

        if (!input_queue_.push(std::move(item))) {
            result_queue_.abort_unsubmitted_task(seq);
            return false;
        }
        ++next_seq_;
        ++submitted_count_;
        if (logger_ && logger_->enabled()) {
            logger_->log("[Producer] queued seq=" + std::to_string(seq) + " (" + desc + ")");
        }
        return true;
    }

    std::uint64_t submitted_count() const {
        return submitted_count_;
    }

private:
    BlockingQueue<QueuedTask>& input_queue_;
    ResultQueue<TaskOutcome>& result_queue_;
    TraceLogger* logger_;
    std::uint64_t next_seq_ = 0;
    std::uint64_t submitted_count_ = 0;
};

}

Pipeline::Pipeline(PipelineConfig config, TraceLogger* logger)
    : config_(config), logger_(logger) {
    if (config_.consumer_count == 0) {
        config_.consumer_count = 1;
    }
}

PipelineStats Pipeline::run(const ProducerCallback& producer, const ResultCallback& aggregator) {
    const auto started_at = std::chrono::steady_clock::now();

    PipelineStats stats;
    stats.tasks_per_consumer.assign(config_.consumer_count, 0);

    TraceLogger owned_logger(config_.trace);
    TraceLogger* active_logger = logger_ ? logger_ : (config_.trace ? &owned_logger : nullptr);

    BlockingQueue<QueuedTask> input_queue(config_.queue_capacity);
    std::size_t result_capacity = 0;
    if (config_.queue_capacity > 0) {
        const std::size_t base = std::max(config_.queue_capacity, config_.consumer_count);
        const std::size_t limit = std::numeric_limits<std::size_t>::max() / 2;
        result_capacity = (base > limit) ? std::numeric_limits<std::size_t>::max() : base * 2;
    }
    ResultQueue<TaskOutcome> result_queue(config_.ordered_results, result_capacity);

    std::thread producer_thread;
    std::vector<std::thread> consumers;
    consumers.reserve(config_.consumer_count);

    PipelineGuard guard{input_queue, result_queue, producer_thread, consumers};

    producer_thread = std::thread([&]() {
        QueueSubmitter submitter(input_queue, result_queue, active_logger);
        try {
            if (producer) {
                producer(submitter);
            }
        } catch (const std::exception& ex) {
            stats.producer_failed = true;
            stats.producer_error = ex.what();
        } catch (...) {
            stats.producer_failed = true;
            stats.producer_error = "unknown producer exception";
        }
        stats.tasks_produced = submitter.submitted_count();
        input_queue.close();
        result_queue.mark_producer_finished();
        if (active_logger && active_logger->enabled()) {
            active_logger->log("[Producer] finished, total tasks=" + std::to_string(stats.tasks_produced));
        }
    });

    for (std::size_t worker_idx = 0; worker_idx < config_.consumer_count; ++worker_idx) {
        consumers.emplace_back([&, worker_idx]() {
            QueuedTask item;
            while (input_queue.pop(item)) {
                TaskOutcome outcome;
                outcome.seq_id = item.seq_id;
                outcome.worker_id = worker_idx;
                outcome.task = std::move(item.task);

                if (active_logger && active_logger->enabled()) {
                    active_logger->log("[Consumer #" + std::to_string(worker_idx) +
                                       "] started seq=" + std::to_string(outcome.seq_id) +
                                       " (" + outcome.task->description() + ")");
                }

                try {
                    outcome.success = outcome.task->process();
                    if (!outcome.success) {
                        outcome.error = "process() returned false";
                    }
                } catch (const std::exception& ex) {
                    outcome.success = false;
                    outcome.error = ex.what();
                } catch (...) {
                    outcome.success = false;
                    outcome.error = "unknown consumer exception";
                }

                if (active_logger && active_logger->enabled()) {
                    active_logger->log("[Consumer #" + std::to_string(worker_idx) +
                                       "] finished seq=" + std::to_string(outcome.seq_id) +
                                       " status=" + (outcome.success ? "ok" : "error"));
                }

                result_queue.push_result(outcome.seq_id, std::move(outcome));
            }
        });
    }

    TaskOutcome outcome;
    while (result_queue.pop_result(outcome)) {
        if (outcome.worker_id < stats.tasks_per_consumer.size()) {
            ++stats.tasks_per_consumer[outcome.worker_id];
        }
        if (outcome.success) {
            ++stats.tasks_succeeded;
        } else {
            ++stats.tasks_failed;
        }
        if (aggregator) {
            aggregator(outcome);
        }
    }

    guard.join_all();

    const auto finished_at = std::chrono::steady_clock::now();
    stats.elapsed_ms = std::chrono::duration<double, std::milli>(finished_at - started_at).count();
    return stats;
}

}
