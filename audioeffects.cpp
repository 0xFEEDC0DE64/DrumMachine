#include "audioeffects.h"
#include <algorithm>
#include <cmath>

AudioEffects::AudioEffects()
{
    for (int i = 0; i < Count; ++i)
        m_target[i].store(m_value[i]);
}

void AudioEffects::set(Parameter p, float v)
{
    m_target[p].store(std::clamp(v, p == Gain ? 0.f : -1.f, 1.f), std::memory_order_relaxed);
}

float AudioEffects::Biquad::tick(float x, int c)
{
    const double y = b0 * x + z1[c];
    z1[c] = b1 * x - a1 * y + z2[c];
    z2[c] = b2 * x - a2 * y;
    // Avoid denormal arithmetic during silent tails, without changing FPU mode.
    if (std::abs(z1[c]) < 1e-25)
        z1[c] = 0;
    if (std::abs(z2[c]) < 1e-25)
        z2[c] = 0;
    return float(y);
}

void AudioEffects::Biquad::clear()
{
    z1[0] = z1[1] = z2[0] = z2[1] = 0;
}

void AudioEffects::update()
{
    bool changed = false;
    for (int i = 0; i < Count; ++i)
    {
        const float target = m_target[i].load(std::memory_order_relaxed);
        if (m_value[i] == target)
            continue;
        m_value[i] += (target - m_value[i]) * .07f; // ~10 ms, independent of callback size
        if (std::abs(target - m_value[i]) < 1e-5f)
            m_value[i] = target;
        changed = true;
    }
    if (!changed)
        return;
    for (int i = 0; i < 5; ++i)
    {
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
        const float control = i < 3 ? m_value[i] : (i == 3 ? -m_value[Sweep] : m_value[Sweep]);
        m_wet[i] = i < 3 ? (control == 0 ? 0.f : 1.f) : std::clamp(control / .05f, 0.f, 1.f);
        if (m_wet[i] == 0)
        {
            m_filters[i].clear();
            continue;
        }
        const double frequency = i == 0 ? 250 : i == 1 ? 1000
                                            : i == 2   ? 4000
                                            : i == 3   ? 18000 * std::pow(35. / 18000, std::max(0.f, (control - .05f) / .95f))
                                                       : 25 * std::pow(16000. / 25, std::max(0.f, (control - .05f) / .95f));
        const double w = 2 * 3.14159265358979323846 * frequency / frameRate;
        const double c = std::cos(w), s = std::sin(w);
        const double A = std::pow(10., control * (control < 0 ? 24 : 12) / 40.);
        if (i == 1)
        { // Peaking EQ, Q=0.7
            const double alpha = s / (2 * .7);
            b0 = 1 + alpha * A;
            b1 = -2 * c;
            b2 = 1 - alpha * A;
            a0 = 1 + alpha / A;
            a1 = -2 * c;
            a2 = 1 - alpha / A;
        }
        else if (i < 3)
        { // Low/high shelves, slope=1
            const double beta = std::sqrt(2 * A) * s;
            if (i == 0)
            {
                b0 = A * ((A + 1) - (A - 1) * c + beta);
                b1 = 2 * A * ((A - 1) - (A + 1) * c);
                b2 = A * ((A + 1) - (A - 1) * c - beta);
                a0 = (A + 1) + (A - 1) * c + beta;
                a1 = -2 * ((A - 1) + (A + 1) * c);
                a2 = (A + 1) + (A - 1) * c - beta;
            }
            else
            {
                b0 = A * ((A + 1) + (A - 1) * c + beta);
                b1 = -2 * A * ((A - 1) + (A + 1) * c);
                b2 = A * ((A + 1) + (A - 1) * c - beta);
                a0 = (A + 1) - (A - 1) * c + beta;
                a1 = 2 * ((A - 1) - (A + 1) * c);
                a2 = (A + 1) - (A - 1) * c - beta;
            }
        }
        else
        { // Butterworth 12 dB/octave sweep
            const double alpha = s / std::sqrt(2.);
            b0 = (1 + (i == 3 ? -c : c)) / 2;
            b1 = (i == 3 ? 2 : -2) * b0;
            b2 = b0;
            a0 = 1 + alpha;
            a1 = -2 * c;
            a2 = 1 - alpha;
        }
        auto &f = m_filters[i];
        f.b0 = b0 / a0;
        f.b1 = b1 / a0;
        f.b2 = b2 / a0;
        f.a1 = a1 / a0;
        f.a2 = a2 / a0;
    }
}

void AudioEffects::process(frame_t *begin, frame_t *end)
{
    for (auto *frame = begin; frame != end; ++frame)
    {
        if (!m_untilUpdate)
        {
            update();
            m_untilUpdate = 32;
        }
        --m_untilUpdate;
        for (int c = 0; c < 2; ++c)
        {
            float x = (*frame)[c];
            for (int i = 0; i < 5; ++i)
                if (m_wet[i])
                    x += m_wet[i] * (m_filters[i].tick(x, c) - x);
            (*frame)[c] = x * m_value[Gain];
        }
    }
}
