#pragma once

#include "core/consumable_object.hpp"
#include "core/trace_logger.hpp"
#include "domain/contact.hpp"
#include "domain/contact_index.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lab2 {

class ContactChunkTask final : public ConsumableObject {
public:
    ContactChunkTask(std::uint64_t chunk_id,
                     std::vector<std::string> lines,
                     IndexKey key,
                     std::size_t simulated_delay_ms = 0,
                     TraceLogger* logger = nullptr);

    bool process() override;
    std::uint64_t id() const override;
    std::string description() const override;

    ContactIndex& local_index() {
        return local_index_;
    }

    std::size_t parsed_count() const {
        return parsed_count_;
    }

    std::size_t invalid_count() const {
        return invalid_count_;
    }

private:
    std::uint64_t chunk_id_;
    std::vector<std::string> lines_;
    std::size_t line_count_ = 0;
    IndexKey key_;
    std::size_t simulated_delay_ms_;
    TraceLogger* logger_;
    ContactIndex local_index_;
    std::size_t parsed_count_ = 0;
    std::size_t invalid_count_ = 0;
};

}
