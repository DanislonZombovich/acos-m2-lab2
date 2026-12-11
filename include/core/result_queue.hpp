#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace lab2 {

template <typename T>
class ResultQueue {
public:
    explicit ResultQueue(bool ordered = false, std::size_t max_pending = 0)
        : ordered_(ordered), max_pending_(max_pending) {}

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
            ++unknown_aborts_;
        }
        cv_.notify_all();
    }

    void abort_unsubmitted_task(std::uint64_t seq_id) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (in_flight_ > 0) {
                --in_flight_;
            }
            if (seq_id >= next_seq_id_) {
                skipped_seq_ids_.insert(seq_id);
                advance_skipped_locked();
            }
        }
        cv_.notify_all();
    }

    void abort() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            aborted_ = true;
        }
        cv_.notify_all();
    }

    void push_result(std::uint64_t seq_id, T result) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (max_pending_ > 0) {
                cv_.wait(lock, [this, seq_id]() {
                    if (aborted_) {
                        return true;
                    }
                    if (ordered_) {
                        advance_skipped_locked();
                        if (seq_id <= next_seq_id_ || unknown_aborts_ > 0) {
                            return true;
                        }
                    }
                    return pending_.size() < max_pending_;
                });
            }
            if (aborted_) {
                if (in_flight_ > 0) {
                    --in_flight_;
                }
                lock.unlock();
                cv_.notify_all();
                return;
            }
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
                if (aborted_) {
                    return true;
                }
                advance_skipped_locked();
                if (pending_.find(next_seq_id_) != pending_.end()) {
                    return true;
                }
                return producer_finished_ && in_flight_ == 0;
            });
            if (aborted_) {
                return false;
            }
            advance_skipped_locked();
            auto it = pending_.find(next_seq_id_);
            if (it == pending_.end()) {
                if (pending_.empty()) {
                    unknown_aborts_ = 0;
                    return false;
                }
                it = pending_.begin();
                next_seq_id_ = it->first;
                while (!skipped_seq_ids_.empty() && *skipped_seq_ids_.begin() <= next_seq_id_) {
                    skipped_seq_ids_.erase(skipped_seq_ids_.begin());
                }
            }
            out = std::move(it->second);
            pending_.erase(it);
            ++next_seq_id_;
            advance_skipped_locked();
            if (pending_.empty() && in_flight_ == 0) {
                unknown_aborts_ = 0;
            }
            lock.unlock();
            cv_.notify_all();
            return true;
        }

        cv_.wait(lock, [this]() {
            return aborted_ || !pending_.empty() || (producer_finished_ && in_flight_ == 0);
        });
        if (aborted_ || pending_.empty()) {
            return false;
        }
        auto it = pending_.begin();
        out = std::move(it->second);
        pending_.erase(it);
        lock.unlock();
        cv_.notify_all();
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
    void advance_skipped_locked() {
        while (skipped_seq_ids_.erase(next_seq_id_) > 0) {
            ++next_seq_id_;
        }
    }

    const bool ordered_;
    const std::size_t max_pending_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::map<std::uint64_t, T> pending_;
    std::set<std::uint64_t> skipped_seq_ids_;
    std::uint64_t next_seq_id_ = 0;
    std::size_t in_flight_ = 0;
    std::size_t unknown_aborts_ = 0;
    bool producer_finished_ = false;
    bool aborted_ = false;
};

}
