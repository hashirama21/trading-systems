#pragma once

#include <iostream>
#include <atomic>
#include <thread>
#include <semaphore>
#include <unistd.h>
#include <sys/syscall.h>

#include "macros.h"

namespace Common {
    inline auto setThreadCore(int core_id) noexcept -> bool {
        cpu_set_t cpuset;
        CPU_ZERO(&cpuset);
        CPU_SET(core_id, &cpuset);
        return (pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) == 0);
    }

    template<typename T, typename... A>
    inline auto createAndStartThread(int core_id, const std::string& name, T&& func, A&&... args) noexcept -> std::thread* {
        std::binary_semaphore ready{0};

        auto t = new std::thread([&ready, core_id, name, f = std::forward<T>(func)](A&&... captured) mutable {
            if (core_id >= 0 && !setThreadCore(core_id)) {
                std::cerr << "Failed to set core affinity for " << name << " to " << core_id << std::endl;
                ready.release();
                exit(EXIT_FAILURE);
            }
            ready.release();
            f(std::forward<A>(captured)...);
        }, std::forward<A>(args)...);

        ready.acquire();
        return t;
    }
}
