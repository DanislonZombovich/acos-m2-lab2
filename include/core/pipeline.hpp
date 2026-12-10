#pragma once

#include "core/consumable_object.hpp"
#include "core/trace_logger.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace lab2 {

struct PipelineConfig {
    std::size_t consumer_count = 4;
    std::size_t queue_capacity = 32;
    bool ordered_results = false;
    bool trace = false;
};

struct TaskOutcome {
    std::uint64_t seq_id = 0;
    std::size_t worker_id = 0;
    bool success = false;
    std::string error;
    std::unique_ptr<ConsumableObject> task;
};

struct PipelineStats {
    std::uint64_t tasks_produced = 0;
    std::uint64_t tasks_succeeded = 0;
    std::uint64_t tasks_failed = 0;
    std::vector<std::uint64_t> tasks_per_consumer;
    double elapsed_ms = 0.0;
    bool producer_failed = false;
    std::string producer_error;
};

class TaskSubmitter {
public:
    virtual ~TaskSubmitter() = default;
    virtual bool submit(std::unique_ptr<ConsumableObject> task) = 0;
};

using ProducerCallback = std::function<void(TaskSubmitter&)>;
using ResultCallback = std::function<void(TaskOutcome&)>;

class Pipeline {
public:
    explicit Pipeline(PipelineConfig config = {}, TraceLogger* logger = nullptr);

    PipelineStats run(const ProducerCallback& producer, const ResultCallback& aggregator);

private:
    PipelineConfig config_;
    TraceLogger* logger_;
};

}
