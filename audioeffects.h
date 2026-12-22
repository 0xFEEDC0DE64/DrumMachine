#pragma once
#include "audioformat.h"
#include <atomic>

// One GUI writer, one audio-thread reader. State and coefficients belong to audio.
class AudioEffects
{
public:
    enum Parameter
    {
        Low,
        Mid,
        High,
        Sweep,
        Gain,
        Count
    };

    AudioEffects();
    void set(Parameter parameter, float value);
    void process(frame_t *begin, frame_t *end);

private:
    struct Biquad
    {
        double b0{1}, b1{}, b2{}, a1{}, a2{};
        double z1[2]{}, z2[2]{};
        float tick(float x, int channel);
        void clear();
    };

    void update();
    std::atomic<float> m_target[Count];
    float m_value[Count]{0, 0, 0, 0, 1};
    Biquad m_filters[5];
    float m_wet[5]{};
    int m_untilUpdate{};
};
