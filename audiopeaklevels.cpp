#include "audiopeaklevels.h"
#include <algorithm>
#include <cmath>

void PeakLevels::publish(float left, float right)
{
    const float maximum[]{left, right};
    for (int c = 0; c < 2; ++c)
    {
        auto previous = peak[c].load(std::memory_order_relaxed);
        while (previous < maximum[c] && !peak[c].compare_exchange_weak(previous, maximum[c], std::memory_order_relaxed))
        {
        }
    }
    if (left > 1 || right > 1)
        clipped.store(true, std::memory_order_relaxed);
}

void PeakLevels::measure(const frame_t *begin, const frame_t *end)
{
    float maximum[2]{};
    for (auto *p = begin; p != end; ++p)
        for (int c = 0; c < 2; ++c)
            maximum[c] = std::max(maximum[c], std::abs((*p)[c]));
    publish(maximum[0], maximum[1]);
}
