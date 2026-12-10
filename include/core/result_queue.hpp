#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <utility>

namespace lab2 {

template <typename T>
class ResultQueue {
public:
    explicit ResultQueue(bool ordered = false)
        : ordered_(ordered) {}

    ResultQueue(const ResultQueue&) = delete;
    ResultQueue& operator=(const ResultQueue&) = delete;

    void register_task() {
        std::lock_guard<std::mutex> lock(mutex_);
        ++in_flight_;
    }

    void mark_producer_finished() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            producer_finished_ = true;
        }
        cv_.notify_all();
    }

    void abort_unsubmitted_task() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (in_flight_ > 0) {
                --in_flight_;
            }
        }
        cv_.notify_all();
    }

    void push_result(std::uint64_t seq_id, T result) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pending_.emplace(seq_id, std::move(result));
            if (in_flight_ > 0) {
                --in_flight_;
            }
        }
        cv_.notify_all();
    }

    bool pop_result(T& out) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (ordered_) {
            cv_.wait(lock, [this]() {
                if (pending_.find(next_seq_id_) != pending_.end()) {
                    return true;
                }
                return producer_finished_ && in_flight_ == 0 && pending_.empty();
            });
            auto it = pending_.find(next_seq_id_);
            if (it == pending_.end()) {
                return false;
            }
            out = std::move(it->second);
            pending_.erase(it);
            ++next_seq_id_;
            return true;
        }

        cv_.wait(lock, [this]() {
            return !pending_.empty() || (producer_finished_ && in_flight_ == 0);
        });
        if (pending_.empty()) {
            return false;
        }
        auto it = pending_.begin();
        out = std::move(it->second);
        pending_.erase(it);
        return true;
    }

    std::size_t pending_results() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return pending_.size();
    }

    std::size_t in_flight() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return in_flight_;
    }

    bool is_finished() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return producer_finished_ && in_flight_ == 0 && pending_.empty();
    }

private:
    const bool ordered_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::map<std::uint64_t, T> pending_;
    std::uint64_t next_seq_id_ = 0;
    std::size_t in_flight_ = 0;
    bool producer_finished_ = false;
};

}
