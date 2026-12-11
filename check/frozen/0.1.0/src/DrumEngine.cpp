// Unofficial Peaks: the drum engine. See DrumEngine.h.
// Copyright (c) 2026 particledots. MIT licence, see LICENSE.
#include "upk010/DrumEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace upk010
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr int kVelocityRamp = 48;           // 1 ms
    constexpr float kFadeStep = 1.0f / 96.0f;   // 2 ms
    constexpr float kAudible = 8.0f / 32768.0f;

    uint16_t toWord (float v)
    {
        return (uint16_t) std::lround (std::min (1.0f, std::max (0.0f, v)) * 65535.0f);
    }

    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 40; ++k)
        {
            term *= (x * x * 0.25) / ((double) k * (double) k);
            sum += term;
        }
        return sum;
    }
}

DrumEngine::DrumEngine()
{
    ch[1].function = ch[1].wanted = kSnareDrum;
    prepare (kCoreRate);
}

void DrumEngine::prepare (double sampleRate)
{
    rateHz = (int64_t) std::llround (sampleRate > 1000.0 ? sampleRate : kCoreRate);
    rate = (double) rateHz;
    direct = rateHz == (int64_t) kCoreRate;
    delay = direct ? kCoreBlock : kTaps / 2 + kCoreBlock;

    if (! direct)
    {
        const double cutoff = 0.92 * std::min (1.0, rate / kCoreRate);      // fraction of 24 kHz
        const double beta = 7.0, half = (double) (kTaps / 2);
        for (int p = 0; p <= kPhases; ++p)
        {
            const double frac = (double) p / (double) kPhases;
            double sum = 0.0;
            double row[kTaps];
            for (int t = 0; t < kTaps; ++t)
            {
                const double x = (double) (t - (kTaps / 2 - 1)) - frac;
                const double a = kPi * cutoff * x;
                const double s = std::fabs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a;
                const double r = x / half;
                const double w = std::fabs (r) >= 1.0 ? 0.0 : besselI0 (beta * std::sqrt (1.0 - r * r)) / besselI0 (beta);
                row[t] = cutoff * s * w;
                sum += row[t];
            }
            for (int t = 0; t < kTaps; ++t)
                table[(size_t) (p * kTaps + t)] = (float) (row[t] / sum);
        }
    }
    reset();
}

void DrumEngine::reset()
{
    random.Seed (0x21);
    for (int i = 0; i < kChannels; ++i)
    {
        auto& c = ch[(size_t) i];
        c.function = c.wanted;
        c.snare.set_random (&random);
        c.fm.set_random (&random);
        // as the module does at power-on: every voice is prepared once
        c.bass.Init();
        c.snare.Init();
        c.fm.Init();
        c.fm.set_sd_range (i == 1);
        c.hat.Init();
        c.needsConfigure = true;
        c.velocityGain = 1.0f;
        c.velocityStep = 0.0f;
        c.velocityRamp = 0;
        c.fade = 1.0f;
        c.quiet = kRing;
        c.head = c.count = 0;
        c.scopeFilled.store (0);
        c.scopePosition = c.scopeSamples = 0;
        c.scopeExtreme = 0.0f;
    }
    ringL.fill (0.0f);
    ringR.fill (0.0f);
    hostTime = 0;
    coreTime = 0;
    started = false;
}

void DrumEngine::setFunction (int channel, int function)
{
    ch[(size_t) channel].wanted = std::min ((int) kNumDrumFunctions - 1, std::max (0, function));
}

void DrumEngine::setKnob (int channel, int knob, float value)
{
    ch[(size_t) channel].target[(size_t) knob] = std::min (1.0f, std::max (0.0f, value));
}

void DrumEngine::setVelocityAmount (int channel, float value)
{
    ch[(size_t) channel].velocityAmount = std::min (1.0f, std::max (0.0f, value));
}

void DrumEngine::setLevel (int channel, float value)
{
    ch[(size_t) channel].levelTarget = std::min (1.0f, std::max (0.0f, value));
}

void DrumEngine::setSplit (bool s) { splitTarget = s ? 1.0f : 0.0f; }

int DrumEngine::latencySamples() const
{
    return (int) std::lround ((double) delay * rate / kCoreRate);
}

void DrumEngine::trigger (int channel, int offset, int velocity)
{
    auto& c = ch[(size_t) channel];
    const int64_t at = ((hostTime + std::max (0, offset)) * (int64_t) kCoreRate) / rateHz;
    const int vel = std::min (127, std::max (1, velocity));
    if (c.count > 0)
    {
        auto& last = c.queue[(size_t) ((c.head + c.count - 1) % kQueue)];
        if (at <= last.time) { last.velocity = vel; return; }      // two hits in one core sample are one hit
    }
    if (c.count == kQueue) return;                                 // more than 256 hits in one block
    c.queue[(size_t) ((c.head + c.count) % kQueue)] = { at, vel };
    ++c.count;
}

void DrumEngine::initVoice (Channel& c)
{
    switch (c.function)
    {
        case kBassDrum:  c.bass.Init(); break;
        case kSnareDrum: c.snare.Init(); break;
        case kHiHat:     c.hat.Init(); break;
        default:         c.fm.Init(); break;
    }
    c.needsConfigure = true;
}

void DrumEngine::configure (Channel& c)
{
    std::array<uint16_t, kKnobs> words;
    for (int k = 0; k < kKnobs; ++k) words[(size_t) k] = toWord (c.current[(size_t) k]);
    if (! c.needsConfigure && words == c.sent) return;
    c.sent = words;
    c.needsConfigure = false;
    auto p = words;
    switch (c.function)
    {
        case kBassDrum:  c.bass.Configure (p.data(), upkfw010::CONTROL_MODE_FULL); break;
        case kSnareDrum: c.snare.Configure (p.data(), upkfw010::CONTROL_MODE_FULL); break;
        case kHiHat:     c.hat.Configure (p.data(), upkfw010::CONTROL_MODE_FULL); break;
        default:         c.fm.Configure (p.data(), upkfw010::CONTROL_MODE_FULL); break;
    }
}

void DrumEngine::renderChannel (Channel& c, int index, float* out)
{
    // a change of function: fade the old voice out (if it sounds), then start the new one as the module does
    if (c.wanted != c.function && (! smoothing || ! started || c.quiet >= 480 || c.fade <= 0.0f))
    {
        c.function = c.wanted;
        initVoice (c);
        c.fade = 1.0f;
    }

    for (int k = 0; k < kKnobs; ++k)
    {
        auto& cur = c.current[(size_t) k];
        const float tgt = c.target[(size_t) k];
        if (! smoothing || ! started || std::fabs (tgt - cur) < 1.0f / 65535.0f) cur = tgt;
        else cur += 0.0104f * (tgt - cur);                       // about 8 ms
    }
    configure (c);

    upkfw010::GateFlags flags[kCoreBlock];
    int velocityAt[kCoreBlock];
    for (int i = 0; i < kCoreBlock; ++i)
    {
        flags[i] = upkfw010::GATE_FLAG_LOW;
        velocityAt[i] = 0;
        // while the old voice is fading out, hits wait (2 ms at most) so that the new voice plays them
        while (c.wanted == c.function && c.count > 0 && c.queue[(size_t) c.head].time <= coreTime + i)
        {
            flags[i] = upkfw010::GATE_FLAG_RISING | upkfw010::GATE_FLAG_HIGH;
            velocityAt[i] = c.queue[(size_t) c.head].velocity;
            c.head = (c.head + 1) % kQueue;
            --c.count;
        }
    }

    int16_t raw[kCoreBlock];
    switch (c.function)
    {
        case kBassDrum:  c.bass.Process (flags, raw, kCoreBlock); break;
        case kSnareDrum: c.snare.Process (flags, raw, kCoreBlock); break;
        case kHiHat:     c.hat.Process (flags, raw, kCoreBlock); break;
        default:         c.fm.Process (flags, raw, kCoreBlock); break;
    }

    const bool record = scopeOn.load (std::memory_order_relaxed);
    for (int i = 0; i < kCoreBlock; ++i)
    {
        if (velocityAt[i] > 0)
        {
            const float gain = 1.0f - c.velocityAmount * (1.0f - (float) velocityAt[i] / 127.0f);
            if (c.quiet >= 480) { c.velocityGain = gain; c.velocityRamp = 0; }
            else
            {
                c.velocityRamp = kVelocityRamp;
                c.velocityStep = (gain - c.velocityGain) / (float) kVelocityRamp;
            }
            hits[(size_t) index].fetch_add (1, std::memory_order_relaxed);
            c.scopeFilled.store (0, std::memory_order_relaxed);
            c.scopePosition = c.scopeSamples = 0;
            c.scopeExtreme = 0.0f;
        }
        if (c.velocityRamp > 0) { c.velocityGain += c.velocityStep; --c.velocityRamp; }

        if (! smoothing || ! started || std::fabs (c.levelTarget - c.level) < 1.0e-4f) c.level = c.levelTarget;
        else c.level += 0.0042f * (c.levelTarget - c.level);     // about 5 ms

        if (c.wanted != c.function) c.fade = std::max (0.0f, c.fade - kFadeStep);
        else if (c.fade < 1.0f)     c.fade = std::min (1.0f, c.fade + kFadeStep);

        const float s = (float) raw[i] / 32768.0f;
        if (std::fabs (s) > kAudible) c.quiet = 0;
        else if (c.quiet < kRing) ++c.quiet;

        out[i] = s * c.velocityGain * (c.level * c.level) * c.fade * kOutputTrim;

        if (record && c.scopePosition < kScopePoints)
        {
            if (std::fabs (s * c.velocityGain) > std::fabs (c.scopeExtreme)) c.scopeExtreme = s * c.velocityGain;
            if (++c.scopeSamples == kScopeBucket)
            {
                c.scope[(size_t) c.scopePosition].store (c.scopeExtreme, std::memory_order_relaxed);
                ++c.scopePosition;
                c.scopeFilled.store (c.scopePosition, std::memory_order_release);
                c.scopeSamples = 0;
                c.scopeExtreme = 0.0f;
            }
        }
    }
}

void DrumEngine::renderCoreBlock()
{
    float a[kCoreBlock], b[kCoreBlock];
    renderChannel (ch[0], 0, a);        // channel 1 first, as the module does: they share the random generator
    renderChannel (ch[1], 1, b);
    for (int i = 0; i < kCoreBlock; ++i)
    {
        if (! smoothing || ! started || std::fabs (splitTarget - split) < 1.0e-4f) split = splitTarget;
        else split += 0.0042f * (splitTarget - split);
        const size_t w = (size_t) ((coreTime + i) & (kRing - 1));
        ringL[w] = a[i] + (1.0f - split) * b[i];
        ringR[w] = b[i] + (1.0f - split) * a[i];
    }
    coreTime += kCoreBlock;
    started = true;
}

void DrumEngine::process (float* left, float* right, int numSamples)
{
    for (int n = 0; n < numSamples; ++n, ++hostTime)
    {
        const int64_t scaled = hostTime * (int64_t) kCoreRate;
        const int64_t base = scaled / rateHz - delay;            // core sample at or just before this output sample
        const int64_t newest = direct ? base : base + kTaps / 2;
        while (coreTime <= newest) renderCoreBlock();

        float l = 0.0f, r = 0.0f;
        if (direct)
        {
            if (base >= 0) { l = ringL[(size_t) (base & (kRing - 1))]; r = ringR[(size_t) (base & (kRing - 1))]; }
        }
        else
        {
            const double frac = (double) (scaled % rateHz) / rate * (double) kPhases;
            const int p = (int) frac;
            const float mix = (float) (frac - (double) p);
            const float* t0 = table.data() + p * kTaps;
            const float* t1 = t0 + kTaps;
            const int64_t first = base - (kTaps / 2 - 1);
            for (int t = 0; t < kTaps; ++t)
            {
                const int64_t i = first + t;
                if (i < 0) continue;
                const float h = t0[t] + (t1[t] - t0[t]) * mix;
                l += h * ringL[(size_t) (i & (kRing - 1))];
                r += h * ringR[(size_t) (i & (kRing - 1))];
            }
        }
        left[n] = l;
        right[n] = r;
    }
}

int DrumEngine::scopeCopy (int channel, float* destination) const
{
    const auto& c = ch[(size_t) channel];
    const int n = std::min (kScopePoints, c.scopeFilled.load (std::memory_order_acquire));
    for (int i = 0; i < n; ++i) destination[i] = c.scope[(size_t) i].load (std::memory_order_relaxed);
    return n;
}
}
