#pragma once

#include <cstdint>
#include <string>

namespace lab2 {

class ConsumableObject {
public:
    virtual ~ConsumableObject() = default;
    virtual bool process() = 0;
    virtual std::uint64_t id() const = 0;
    virtual std::string description() const = 0;
};

}
