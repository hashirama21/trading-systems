#pragma once

#include <vector>
#include <atomic>

#include "macros.h"

namespace Common {
    // Single-Producer Single-Consumer lock-free ring buffer.
    // Contract: exactly one thread writes (getNextToWriteTo/updateWriteIndex),
    //           exactly one thread reads (getNextToRead/updateReadIndex).
    template<typename T>
    class LFQueue final {
    public:
        explicit LFQueue(std::size_t num_elems)
            : store_(num_elems, T()) {}

        auto getNextToWriteTo() noexcept { return &store_[next_write_index_]; }

        auto updateWriteIndex() noexcept {
            next_write_index_ = (next_write_index_ + 1) % store_.size();
            ++num_elements_;
        }

        auto getNextToRead() const noexcept -> const T* {
            return size() ? &store_[next_read_index_] : nullptr;
        }

        auto updateReadIndex() noexcept {
            next_read_index_ = (next_read_index_ + 1) % store_.size();
            ASSERT(num_elements_ != 0, "Read from empty LFQueue on thread:" + std::to_string(pthread_self()));
            --num_elements_;
        }

        auto size() const noexcept { return num_elements_.load(); }

        LFQueue() = delete;
        LFQueue(const LFQueue&) = delete;
        LFQueue(LFQueue&&) = delete;
        LFQueue& operator=(const LFQueue&) = delete;
        LFQueue& operator=(LFQueue&&) = delete;

    private:
        std::vector<T>      store_;
        std::atomic<size_t> next_write_index_{0};
        std::atomic<size_t> next_read_index_{0};
        std::atomic<size_t> num_elements_{0};
    };
}
