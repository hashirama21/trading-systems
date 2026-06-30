#pragma once

#include "quill/LogMacros.h"

namespace Common {
    inline auto rdtsc() noexcept {
        unsigned int lo, hi;
        __asm__ __volatile__ ("rdtsc" : "=a" (lo), "=d" (hi));
        return ((uint64_t) hi << 32) | lo;
    }
}

#define START_MEASURE(TAG) const auto TAG = Common::rdtsc()

#define END_MEASURE(TAG, LOGGER) \
    do { \
        const auto _end = Common::rdtsc(); \
        LOG_DEBUG(LOGGER, "RDTSC " #TAG " {}", (_end - TAG)); \
    } while(false)

#define TTT_MEASURE(TAG, LOGGER) \
    do { \
        const auto TAG = Common::getCurrentNanos(); \
        LOG_DEBUG(LOGGER, "TTT " #TAG " {}", TAG); \
    } while(false)
