#pragma once

#include <cstdint>
#include <vector>
#include <string>

#include "macros.h"

namespace Common {
    template<typename T>
    class MemPool final {
    public:
        explicit MemPool(std::size_t num_elems)
            : store_(num_elems, {T(), true}) {
            ASSERT(reinterpret_cast<const ObjectBlock*>(&store_[0].object_) == &store_[0],
                   "T object must be first member of ObjectBlock.");
        }

        template<typename... Args>
        T* allocate(Args... args) noexcept {
            auto obj_block = &store_[next_free_index_];
#ifndef NDEBUG
            ASSERT(obj_block->is_free_, "Expected free ObjectBlock at index:" + std::to_string(next_free_index_));
#endif
            T* ret = new(&obj_block->object_) T(args...);
            obj_block->is_free_ = false;
            updateNextFreeIndex();
            return ret;
        }

        auto deallocate(const T* elem) noexcept {
            const auto elem_index = (reinterpret_cast<const ObjectBlock*>(elem) - &store_[0]);
#ifndef NDEBUG
            ASSERT(elem_index >= 0 && static_cast<size_t>(elem_index) < store_.size(),
                   "Element not from this pool.");
            ASSERT(!store_[elem_index].is_free_,
                   "Expected in-use ObjectBlock at index:" + std::to_string(elem_index));
#endif
            store_[elem_index].is_free_ = true;
        }

        MemPool() = delete;
        MemPool(const MemPool&) = delete;
        MemPool(MemPool&&) = delete;
        MemPool& operator=(const MemPool&) = delete;
        MemPool& operator=(MemPool&&) = delete;

    private:
        struct ObjectBlock {
            T    object_;
            bool is_free_ = true;
        };

        std::vector<ObjectBlock> store_;
        size_t next_free_index_ = 0;

        auto updateNextFreeIndex() noexcept {
            const auto initial = next_free_index_;
            while (!store_[next_free_index_].is_free_) {
                if (UNLIKELY(++next_free_index_ == store_.size()))
                    next_free_index_ = 0;
#ifndef NDEBUG
                ASSERT(next_free_index_ != initial, "Memory Pool out of space.");
#endif
            }
        }
    };
}
