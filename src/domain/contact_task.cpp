#include "domain/contact_task.hpp"

#include <chrono>
#include <sstream>
#include <thread>
#include <utility>

namespace lab2 {

ContactChunkTask::ContactChunkTask(std::uint64_t chunk_id,
                                   std::vector<std::string> lines,
                                   IndexKey key,
                                   std::size_t simulated_delay_ms,
                                   TraceLogger* logger)
    : chunk_id_(chunk_id),
      lines_(std::move(lines)),
      line_count_(lines_.size()),
      key_(key),
      simulated_delay_ms_(simulated_delay_ms),
      logger_(logger) {}

bool ContactChunkTask::process() {
    if (logger_ && logger_->enabled()) {
        std::ostringstream oss;
        oss << "[Task #" << chunk_id_ << "] processing " << lines_.size() << " lines...";
        logger_->log(oss.str());
    }

    if (simulated_delay_ms_ > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(simulated_delay_ms_));
    }

    for (const auto& line : lines_) {
        auto parsed = Contact::parse(line);
        if (parsed.has_value()) {
            local_index_.add(std::move(*parsed), key_);
            ++parsed_count_;
        } else {
            ++invalid_count_;
        }
    }

    lines_.clear();
    lines_.shrink_to_fit();

    if (logger_ && logger_->enabled()) {
        std::ostringstream oss;
        oss << "[Task #" << chunk_id_ << "] done: parsed=" << parsed_count_
            << ", invalid=" << invalid_count_;
        logger_->log(oss.str());
    }

    return true;
}

std::uint64_t ContactChunkTask::id() const {
    return chunk_id_;
}

std::string ContactChunkTask::description() const {
    return "chunk#" + std::to_string(chunk_id_) + " (" + std::to_string(line_count_) + " lines)";
}

}
