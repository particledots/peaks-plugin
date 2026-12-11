// Unofficial Peaks: the drum engine (plain C++, no JUCE).
//
// Two channels, each running one of the four drum voices from the firmware (engine/include/upk/fw). The voices run the
// way the module runs them: at 48 kHz, in blocks of 4 samples, channel 1 then channel 2, sharing one random generator.
// The result is converted to the host's sample rate with a windowed-sinc filter (copied straight through at 48 kHz).
//
// Copyright (c) 2026 particledots. MIT licence, see LICENSE.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "upk010/fw/bass_drum.h"
#include "upk010/fw/fm_drum.h"
#include "upk010/fw/high_hat.h"
#include "upk010/fw/snare_drum.h"

namespace upk010
{
enum DrumFunction { kBassDrum = 0, kSnareDrum, kHiHat, kFmDrum, kNumDrumFunctions };

class DrumEngine
{
public:
    static constexpr int kChannels = 2;
    static constexpr int kKnobs = 4;
    static constexpr double kCoreRate = 48000.0;
    static constexpr int kCoreBlock = 4;
    static constexpr int kTaps = 32;                    // length of the rate converter
    static constexpr int kPhases = 512;
    static constexpr int kScopePoints = 128;
    static constexpr int kScopeBucket = 72;             // core samples per scope point (1.5 ms)
    static constexpr float kOutputTrim = 0.5f;          // so that even both channels at full level cannot pass 0 dBFS

    DrumEngine();

    // Call before processing (not from the audio thread's process): builds the rate converter and clears everything.
    void prepare (double sampleRate);
    // Back to power-on: silence, the firmware's random seed, knobs and settings kept.
    void reset();

    void setFunction (int channel, int function);
    void setKnob (int channel, int knob, float value01);     // 0..1, 0.5 = the module's centre
    void setVelocityAmount (int channel, float value01);     // 0 = every hit full, 1 = fully follows velocity
    void setLevel (int channel, float value01);
    void setSplit (bool split);                              // false: both channels on both sides
    void setSmoothing (bool on) { smoothing = on; }          // off only in the comparison with the firmware

    // A hit at 'offset' samples into the next process() call (offsets must not go backwards for a channel).
    void trigger (int channel, int offset, int velocity);

    void process (float* left, float* right, int numSamples);

    int latencySamples() const;                              // at the host's rate
    int function (int channel) const { return ch[(size_t) channel].function; }

    // For the panel (safe to call from the message thread).
    void setScopeActive (bool on) { scopeOn.store (on); }
    int hitCount (int channel) const { return hits[(size_t) channel].load(); }
    int scopeCopy (int channel, float* destination) const;   // returns the number of points filled

private:
    static constexpr int kRing = 1024;                       // core samples kept (power of two)
    static constexpr int kQueue = 256;

    struct Hit { int64_t time; int velocity; };

    struct Channel
    {
        upkfw010::BassDrum bass;
        upkfw010::SnareDrum snare;
        upkfw010::HighHat hat;
        upkfw010::FmDrum fm;

        int function = kBassDrum;       // running now
        int wanted = kBassDrum;         // chosen
        std::array<float, kKnobs> target { 0.5f, 0.5f, 0.5f, 0.5f }, current { 0.5f, 0.5f, 0.5f, 0.5f };
        std::array<uint16_t, kKnobs> sent {};
        bool needsConfigure = true;

        float velocityAmount = 0.5f;
        float velocityGain = 1.0f, velocityStep = 0.0f;
        int velocityRamp = 0;
        float levelTarget = 0.8f, level = 0.8f;
        float fade = 1.0f;              // used when the function changes while it sounds
        int quiet = kRing;              // core samples since the voice was audible

        std::array<Hit, kQueue> queue {};
        int head = 0, count = 0;

        // panel recording
        std::array<std::atomic<float>, kScopePoints> scope {};
        std::atomic<int> scopeFilled { 0 };
        int scopePosition = 0, scopeSamples = 0;
        float scopeExtreme = 0.0f;
    };

    void initVoice (Channel&);
    void configure (Channel&);
    void renderCoreBlock();
    void renderChannel (Channel&, int index, float* out);

    std::array<Channel, kChannels> ch;
    upkfw010::Random random;

    std::array<std::atomic<int>, kChannels> hits {};
    std::atomic<bool> scopeOn { false };
    bool smoothing = true;
    bool started = false;               // false until the first block: settings jump instead of gliding
    float splitTarget = 0.0f, split = 0.0f;

    // rate conversion
    double rate = kCoreRate;
    int64_t rateHz = 48000;
    bool direct = true;
    int delay = kCoreBlock;             // core samples
    std::array<float, (kPhases + 1) * kTaps> table {};
    std::array<float, kRing> ringL {}, ringR {};
    int64_t hostTime = 0;               // host samples processed
    int64_t coreTime = 0;               // core samples rendered
};
}
