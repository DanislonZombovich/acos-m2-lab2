#pragma once

#include <iostream>
#include <mutex>
#include <string_view>

namespace lab2 {

class TraceLogger {
public:
    explicit TraceLogger(bool enabled = false, std::ostream& out = std::cout)
        : enabled_(enabled), out_(out) {}

    void log(std::string_view message) {
        if (!enabled_) {
            return;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        out_ << message << '\n';
    }

    bool enabled() const {
        return enabled_;
    }

private:
    bool enabled_;
    std::ostream& out_;
    std::mutex mutex_;
};

}
