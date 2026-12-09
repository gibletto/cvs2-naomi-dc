/*
 * test_net_clock.h  For test_net_delay.c: GekkoNet built with this header first (-include) reads the test's clock,
 * not the machine's, so that a run goes as fast as the machine can and comes out the same each time.
 */

#pragma once

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

extern "C" long long test_net_now_us;

namespace std {
namespace chrono {
struct test_net_clock {
    typedef microseconds duration;
    typedef duration::rep rep;
    typedef duration::period period;
    typedef chrono::time_point<test_net_clock, duration> time_point;
    static const bool is_steady = true;
    static time_point now() noexcept {
        return time_point(duration(test_net_now_us));
    }
};
}
}

#define steady_clock test_net_clock
