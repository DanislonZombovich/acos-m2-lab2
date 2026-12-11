#include "core/blocking_queue.hpp"
#include "core/consumable_object.hpp"
#include "core/pipeline.hpp"
#include "core/result_queue.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

void check_true(bool cond, const char* msg, int line) {
    if (!cond) {
        std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
        std::exit(1);
    }
}

#define CHECK(expr) check_true(static_cast<bool>(expr), #expr, __LINE__)

class DummyTask final : public lab2::ConsumableObject {
public:
    DummyTask(std::uint64_t id, int value, int delay_ms = 0, bool fail = false, bool throw_exc = false)
        : id_(id), value_(value), delay_ms_(delay_ms), fail_(fail), throw_exc_(throw_exc) {}

    bool process() override {
        if (delay_ms_ > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms_));
        }
        if (throw_exc_) {
            throw std::runtime_error("simulated task exception");
        }
        if (fail_) {
            return false;
        }
        result_ = value_ * 2;
        return true;
    }

    std::uint64_t id() const override {
        return id_;
    }

    std::string description() const override {
        return "dummy#" + std::to_string(id_);
    }

    int result() const {
        return result_;
    }

private:
    std::uint64_t id_;
    int value_;
    int delay_ms_;
    bool fail_;
    bool throw_exc_;
    int result_ = 0;
};

void test_blocking_queue_fifo_and_close() {
    lab2::BlockingQueue<int> q(4);
    CHECK(q.capacity() == 4);
    CHECK(q.push(10));
    CHECK(q.push(20));
    CHECK(q.size() == 2);

    int v = 0;
    CHECK(q.pop(v) && v == 10);
    CHECK(q.pop(v) && v == 20);
    CHECK(q.size() == 0);
    CHECK(!q.try_pop(v));

    q.close();
    CHECK(q.is_closed());
    CHECK(!q.push(30));
    CHECK(!q.pop(v));
}

void test_blocking_queue_bounded_backpressure() {
    lab2::BlockingQueue<int> q(2);
    CHECK(q.try_push(1));
    CHECK(q.try_push(2));
    CHECK(!q.try_push(3));

    std::atomic<bool> third_pushed{false};
    std::thread producer([&]() {
        CHECK(q.push(3));
        third_pushed.store(true);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(!third_pushed.load());

    int v = 0;
    CHECK(q.pop(v) && v == 1);
    producer.join();
    CHECK(third_pushed.load());
    CHECK(q.pop(v) && v == 2);
    CHECK(q.pop(v) && v == 3);
}

void test_result_queue_ordered_and_multi_producer() {
    lab2::ResultQueue<int> rq(true);
    rq.register_task();
    rq.register_task();
    rq.register_task();
    rq.mark_producer_finished();

    std::thread t1([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        rq.push_result(0, 100);
    });
    std::thread t2([&]() {
        rq.push_result(2, 300);
    });
    std::thread t3([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        rq.push_result(1, 200);
    });

    std::vector<int> out;
    int val = 0;
    while (rq.pop_result(val)) {
        out.push_back(val);
    }

    t1.join();
    t2.join();
    t3.join();

    CHECK((out == std::vector<int>{100, 200, 300}));
    CHECK(rq.is_finished());
}

void test_pipeline_ordered_streaming_and_errors() {
    lab2::PipelineConfig cfg;
    cfg.consumer_count = 4;
    cfg.queue_capacity = 3;
    cfg.ordered_results = true;
    cfg.trace = false;

    lab2::Pipeline pipeline(cfg);
    std::vector<std::uint64_t> seen_seq;
    long long sum = 0;

    const auto stats = pipeline.run(
        [](lab2::TaskSubmitter& submitter) {
            for (int i = 0; i < 12; ++i) {
                const bool fail = (i == 5);
                const bool throw_exc = (i == 9);
                const int delay = (12 - i);
                auto task = std::make_unique<DummyTask>(
                    static_cast<std::uint64_t>(i + 100), i + 1, delay, fail, throw_exc);
                CHECK(submitter.submit(std::move(task)));
            }
        },
        [&](lab2::TaskOutcome& outcome) {
            seen_seq.push_back(outcome.seq_id);
            if (outcome.success) {
                auto* dt = dynamic_cast<DummyTask*>(outcome.task.get());
                CHECK(dt != nullptr);
                sum += dt->result();
            }
        });

    CHECK(!stats.producer_failed);
    CHECK(stats.tasks_produced == 12);
    CHECK(stats.tasks_succeeded == 10);
    CHECK(stats.tasks_failed == 2);
    CHECK(seen_seq.size() == 12);
    for (std::size_t i = 0; i < seen_seq.size(); ++i) {
        CHECK(seen_seq[i] == i);
    }

    long long expected = 0;
    for (int i = 0; i < 12; ++i) {
        if (i != 5 && i != 9) {
            expected += (i + 1) * 2;
        }
    }
    CHECK(sum == expected);
}

void test_pipeline_empty_and_producer_exception() {
    lab2::Pipeline pipeline({2, 4, false, false});
    const auto empty_stats = pipeline.run(
        [](lab2::TaskSubmitter&) {},
        [](lab2::TaskOutcome&) { CHECK(false); });
    CHECK(empty_stats.tasks_produced == 0);
    CHECK(empty_stats.tasks_succeeded == 0);
    CHECK(empty_stats.tasks_failed == 0);
    CHECK(!empty_stats.producer_failed);

    std::size_t collected = 0;
    const auto err_stats = pipeline.run(
        [](lab2::TaskSubmitter& submitter) {
            CHECK(submitter.submit(std::make_unique<DummyTask>(1, 7)));
            throw std::runtime_error("disk read failure");
        },
        [&](lab2::TaskOutcome& outcome) {
            CHECK(outcome.success);
            ++collected;
        });
    CHECK(err_stats.producer_failed);
    CHECK(err_stats.producer_error == "disk read failure");
    CHECK(err_stats.tasks_produced == 1);
    CHECK(collected == 1);
}

void test_pipeline_high_volume_unordered() {
    lab2::PipelineConfig cfg;
    cfg.consumer_count = 4;
    cfg.queue_capacity = 2;
    cfg.ordered_results = false;

    lab2::Pipeline pipeline(cfg);
    long long sum = 0;
    const auto stats = pipeline.run(
        [](lab2::TaskSubmitter& submitter) {
            for (int i = 1; i <= 500; ++i) {
                CHECK(submitter.submit(std::make_unique<DummyTask>(static_cast<std::uint64_t>(i), i)));
            }
        },
        [&](lab2::TaskOutcome& outcome) {
            CHECK(outcome.success);
            auto* dt = dynamic_cast<DummyTask*>(outcome.task.get());
            CHECK(dt != nullptr);
            sum += dt->result();
        });

    CHECK(stats.tasks_produced == 500);
    CHECK(stats.tasks_succeeded == 500);
    CHECK(stats.tasks_failed == 0);
    CHECK(sum == 500LL * 501LL);
}

void test_result_queue_ordered_gap_and_bounded_backpressure() {
    {
        lab2::ResultQueue<int> rq(true);
        rq.register_task();
        rq.register_task();
        rq.register_task();
        rq.abort_unsubmitted_task();
        rq.mark_producer_finished();
        rq.push_result(0, 10);
        rq.push_result(2, 30);

        std::vector<int> out;
        int val = 0;
        while (rq.pop_result(val)) {
            out.push_back(val);
        }
        CHECK((out == std::vector<int>{10, 30}));
        CHECK(rq.is_finished());
    }

    {
        lab2::ResultQueue<int> rq(true, 2);
        rq.register_task();
        rq.register_task();
        rq.register_task();
        rq.mark_producer_finished();

        std::atomic<bool> second_pushed{false};
        rq.push_result(1, 200);
        rq.push_result(2, 300);

        std::thread blocked_pusher([&]() {
            rq.register_task();
            rq.push_result(3, 400);
            second_pushed.store(true);
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        CHECK(!second_pushed.load());

        rq.push_result(0, 100);
        int v = 0;
        CHECK(rq.pop_result(v) && v == 100);
        CHECK(rq.pop_result(v) && v == 200);
        blocked_pusher.join();
        CHECK(second_pushed.load());
        CHECK(rq.pop_result(v) && v == 300);
        CHECK(rq.pop_result(v) && v == 400);
        CHECK(!rq.pop_result(v));
    }

    {
        lab2::ResultQueue<int> rq(true, 2);
        rq.register_task();
        rq.register_task();
        rq.register_task();
        rq.register_task();
        rq.abort_unsubmitted_task(0);
        rq.push_result(1, 200);
        rq.push_result(2, 300);

        std::atomic<bool> third_pushed{false};
        std::thread pusher([&]() {
            rq.push_result(3, 400);
            third_pushed.store(true);
        });

        int v = 0;
        CHECK(rq.pop_result(v) && v == 200);
        CHECK(rq.pop_result(v) && v == 300);
        rq.mark_producer_finished();
        pusher.join();
        CHECK(third_pushed.load());
        CHECK(rq.pop_result(v) && v == 400);
        CHECK(!rq.pop_result(v));
    }

    {
        lab2::ResultQueue<int> rq(true, 2);
        rq.register_task();
        rq.register_task();
        rq.register_task();
        rq.register_task();
        rq.abort_unsubmitted_task();
        rq.push_result(1, 20);
        rq.push_result(2, 30);

        std::thread pusher([&]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            rq.push_result(3, 40);
            rq.mark_producer_finished();
        });

        std::vector<int> out;
        int v = 0;
        while (rq.pop_result(v)) {
            out.push_back(v);
        }
        pusher.join();
        CHECK((out == std::vector<int>{20, 30, 40}));
        CHECK(rq.is_finished());
    }
}

void test_pipeline_aggregator_exception_joins_cleanly() {
    lab2::PipelineConfig cfg;
    cfg.consumer_count = 2;
    cfg.queue_capacity = 2;
    cfg.ordered_results = false;

    lab2::Pipeline pipeline(cfg);
    bool threw = false;
    try {
        pipeline.run(
            [](lab2::TaskSubmitter& submitter) {
                for (int i = 0; i < 20; ++i) {
                    if (!submitter.submit(std::make_unique<DummyTask>(static_cast<std::uint64_t>(i), i, 5))) {
                        break;
                    }
                }
            },
            [](lab2::TaskOutcome&) {
                throw std::runtime_error("aggregator failure");
            });
    } catch (const std::runtime_error& ex) {
        threw = (std::string(ex.what()) == "aggregator failure");
    }
    CHECK(threw);
}

void test_trace_logger_and_zero_consumers() {
    std::ostringstream oss;
    lab2::TraceLogger logger(true, oss);
    lab2::Pipeline pipeline({0, 2, false, true}, &logger);
    const auto stats = pipeline.run(
        [](lab2::TaskSubmitter& submitter) {
            CHECK(submitter.submit(std::make_unique<DummyTask>(1, 5)));
        },
        [](lab2::TaskOutcome& outcome) {
            CHECK(outcome.success);
        });
    CHECK(stats.tasks_per_consumer.size() == 1);
    CHECK(stats.tasks_per_consumer[0] == 1);
    const std::string log_text = oss.str();
    CHECK(log_text.find("[Producer] queued seq=0") != std::string::npos);
    CHECK(log_text.find("[Consumer #0] started seq=0") != std::string::npos);
    CHECK(log_text.find("[Consumer #0] finished seq=0 status=ok") != std::string::npos);

    std::streambuf* old_cout = std::cout.rdbuf();
    std::ostringstream captured_cout;
    std::cout.rdbuf(captured_cout.rdbuf());
    try {
        lab2::Pipeline owned_trace_pipeline({1, 2, true, true});
        const auto owned_stats = owned_trace_pipeline.run(
            [](lab2::TaskSubmitter& submitter) {
                CHECK(submitter.submit(std::make_unique<DummyTask>(2, 9)));
            },
            [](lab2::TaskOutcome& outcome) {
                CHECK(outcome.success);
            });
        CHECK(owned_stats.tasks_succeeded == 1);
    } catch (...) {
        std::cout.rdbuf(old_cout);
        throw;
    }
    std::cout.rdbuf(old_cout);
    CHECK(captured_cout.str().find("[Producer] queued seq=0") != std::string::npos);
    CHECK(captured_cout.str().find("[Consumer #0] finished seq=0 status=ok") != std::string::npos);
}

}

int main() {
    test_blocking_queue_fifo_and_close();
    test_blocking_queue_bounded_backpressure();
    test_result_queue_ordered_and_multi_producer();
    test_pipeline_ordered_streaming_and_errors();
    test_pipeline_empty_and_producer_exception();
    test_pipeline_high_volume_unordered();
    test_result_queue_ordered_gap_and_bounded_backpressure();
    test_pipeline_aggregator_exception_joins_cleanly();
    test_trace_logger_and_zero_consumers();
    std::cout << "test_pipeline: all tests passed\n";
    return 0;
}
