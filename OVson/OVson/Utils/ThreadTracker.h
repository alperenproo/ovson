#pragma once
#include "SafeGuard.h"
#include <atomic>
#include <thread>
#include <utility>
#include <windows.h>

namespace ThreadTracker {
    extern std::atomic<int> g_activeThreads;

    extern std::atomic<bool> g_shouldStop;

    inline bool shouldStop() {
        return g_shouldStop.load(std::memory_order_acquire);
    }
    inline void requestStop() {
        g_shouldStop.store(true, std::memory_order_release);
    }
    inline void resetStop() {
        g_shouldStop.store(false, std::memory_order_release);
    }

    inline void increment() { g_activeThreads++; }
    inline void decrement() { g_activeThreads--; }

    inline void waitForAll() {
        int retries = 0;
        while (g_activeThreads > 0 && retries < 500) {
            Sleep(10);
            retries++;
        }
    }

    template <class Fn>
    bool spawn(const char *name, Fn &&fn, int maxActive = 64) {
        if (shouldStop()) return false;
        if (g_activeThreads.load() >= maxActive) return false;
        increment();
        try {
            std::thread([name, task = std::forward<Fn>(fn)]() mutable {
                SafeGuard::installSehTranslator();
                SafeGuard::run(name, [&]() {
                    if (!shouldStop()) task();
                });
                decrement();
            }).detach();
        } catch (...) {
            decrement();  // could not create the thread
            return false;
        }
        return true;
    }
}
