#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>

// GUI publishes a fixed-size pattern. Audio never waits for the editor.
class StepSequencer
{
public:
    static constexpr int MaxSteps = 4096;

    struct Pattern
    {
        std::array<uint32_t, MaxSteps> steps{};
        int length{16};
        double bpm{120};
    };

    struct Slice
    {
        int frames;
        uint32_t triggers{}, stops{};
    };

    void setPattern(const Pattern &pattern);

    void setPlaying(bool playing)
    {
        m_playing.store(playing);
    }

    bool playing() const
    {
        return m_playing.load();
    }

    void stop()
    {
        m_playing = false;
        seek(0);
    }

    void seek(int step)
    {
        m_seek.store(step);
        m_visible.store(step);
    }

    int currentStep() const
    {
        return m_visible.load();
    }

    // Called only by the audio callback, once per block then once per slice.
    void beginBlock();
    Slice nextSlice(int maximumFrames);

private:
    std::mutex m_mutex;
    Pattern m_pending, m_audio;
    std::atomic<bool> m_playing{false};
    std::atomic<int> m_seek{-1}, m_visible{0};
    bool m_running{};
    int m_next{};
    double m_remaining{};
    uint32_t m_active{}, m_stops{};
};
