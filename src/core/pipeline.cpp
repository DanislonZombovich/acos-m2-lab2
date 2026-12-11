#include "core/pipeline.hpp"

#include "core/blocking_queue.hpp"
#include "core/result_queue.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <limits>
#include <sstream>
#include <thread>
#include <utility>

namespace lab2 {

namespace {

struct QueuedTask {
    std::uint64_t seq_id = 0;
    std::unique_ptr<ConsumableObject> task;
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
        const std::string desc = task->description();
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
            std::ostringstream oss;
            oss << "[Producer] queued seq=" << seq << " (" << desc << ")";
            logger_->log(oss.str());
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
    const std::size_t max_half = std::numeric_limits<std::size_t>::max() / 2;
    const std::size_t doubled_queue =
        config_.queue_capacity > max_half ? std::numeric_limits<std::size_t>::max() : config_.queue_capacity * 2;
    const std::size_t doubled_consumers =
        config_.consumer_count > max_half ? std::numeric_limits<std::size_t>::max() : config_.consumer_count * 2;
    const std::size_t result_capacity =
        config_.queue_capacity > 0
            ? std::max<std::size_t>(doubled_queue, doubled_consumers)
            : 0;
    ResultQueue<TaskOutcome> result_queue(config_.ordered_results, result_capacity);

    std::thread producer_thread;
    std::vector<std::thread> consumers;
    consumers.reserve(config_.consumer_count);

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
    } guard{input_queue, result_queue, producer_thread, consumers};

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
            std::ostringstream oss;
            oss << "[Producer] finished, total tasks=" << stats.tasks_produced;
            active_logger->log(oss.str());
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
                    std::ostringstream oss;
                    oss << "[Consumer #" << worker_idx << "] started seq=" << outcome.seq_id
                        << " (" << outcome.task->description() << ")";
                    active_logger->log(oss.str());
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
                    std::ostringstream oss;
                    oss << "[Consumer #" << worker_idx << "] finished seq=" << outcome.seq_id
                        << " status=" << (outcome.success ? "ok" : "error");
                    active_logger->log(oss.str());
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
