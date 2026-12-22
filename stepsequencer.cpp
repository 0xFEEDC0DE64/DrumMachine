#include "stepsequencer.h"
#include "audioformat.h"
#include <algorithm>
#include <cmath>

void StepSequencer::setPattern(const Pattern &pattern)
{
    std::lock_guard<std::mutex> lock{m_mutex};
    m_pending = pattern;
    m_pending.length = std::clamp(pattern.length, 1, MaxSteps);
    m_pending.bpm = std::clamp(pattern.bpm, 20., 400.);
}

void StepSequencer::beginBlock()
{
    {
        std::unique_lock<std::mutex> lock{m_mutex, std::try_to_lock};
        if (lock.owns_lock())
        {
            m_remaining *= m_audio.bpm / m_pending.bpm;
            m_audio = m_pending;
        }
    }
    const bool running = m_playing.load();
    if (!running && m_running)
    {
        m_stops |= m_active;
        m_active = 0;
    }
    m_running = running;
    const int seek = m_seek.exchange(-1);
    if (seek >= 0)
    {
        m_stops |= m_active;
        m_active = 0;
        m_next = std::clamp(seek, 0, m_audio.length - 1);
        m_remaining = 0;
        m_visible = m_next;
    }
    m_next %= m_audio.length;
}

StepSequencer::Slice StepSequencer::nextSlice(int maximumFrames)
{
    Slice result{maximumFrames, 0, m_stops};
    m_stops = 0;
    if (!m_running || maximumFrames <= 0)
        return result;
    if (m_remaining <= 0)
    {
        result.triggers = m_audio.steps[m_next] & 0x00ffffffu;
        m_active |= result.triggers;
        m_visible = m_next;
        m_next = (m_next + 1) % m_audio.length;
        m_remaining += frameRate * 60. / m_audio.bpm / 4.;
    }
    result.frames = std::min(maximumFrames, std::max(1, int(std::ceil(m_remaining))));
    m_remaining -= result.frames;
    return result;
}
