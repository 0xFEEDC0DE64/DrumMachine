#pragma once
#include "audioformat.h"
#include <atomic>

// One audio producer, one GUI consumer. Peaks survive between GUI refreshes.
struct PeakLevels
{
    static_assert(std::atomic<float>::is_always_lock_free);
    std::atomic<float> peak[2]{};
    std::atomic<bool> clipped{false};
    void publish(float left, float right);
    void measure(const frame_t *begin, const frame_t *end);
};
