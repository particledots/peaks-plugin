// Unofficial Peaks Mod: the modulation engine (plain C++, no JUCE).
//
// Two channels, each running one of the firmware's modulation or trigger functions (engine/include/upk/fw), the way the
// module runs them: 48,000 times a second, in blocks of 4, channel 1 then channel 2, sharing one random generator.
// MIDI notes become the module's trigger inputs; the module's output voltages become MIDI CC and notes.
//
// Copyright (c) 2026 particledots. MIT licence, see LICENSE.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "upk/CcStream.h"
#include "upk/fw/bouncing_ball.h"
#include "upk/fw/lfo.h"
#include "upk/fw/mini_sequencer.h"
#include "upk/fw/multistage_envelope.h"
#include "upk/fw/pulse_randomizer.h"
#include "upk/fw/pulse_shaper.h"

namespace upk
{
// the order of the plugin's Function menu
enum ModFunctionId { kModAdsr = 0, kModAd, kModLfo, kModTapLfo, kModBall, kModSequencer, kModShaper, kModRandomizer, kNumModFunctions };
enum ModSendAs { kSendCc = 0, kSendNote, kSendBoth };

inline bool modIsPulse (int f)   { return f == kModShaper || f == kModRandomizer; }
inline bool modSendsNotes (int f, int sendAs) { return (modIsPulse (f) || f == kModSequencer) && sendAs != kSendCc; }
inline bool modSendsCc (int f, int sendAs)    { return ! (modIsPulse (f) || f == kModSequencer) || sendAs != kSendNote; }

// CC numbers. A channel's value goes out as 14 bits (coarse + fine); a pulse function's on/off on one CC.
inline constexpr int kModCoarseCc[2] = { 14, 15 };
inline constexpr int kModFineCc[2]   = { 46, 47 };
inline constexpr int kModPulseCc[2]  = { 85, 86 };

struct ModSettings
{
    int function = kModLfo;
    std::array<float, 4> knob { 0.5f, 0.5f, 0.5f, 0.5f };   // 0..1
    int note = -1;          // trigger note, -1 = any
    int resetNote = -1;     // sequencer reset note, -1 = off
    int sendAs = kSendCc;
    int outNote = 36;
    int snap = 0, scale = 0, key = 0;
};

class ModEngine
{
public:
    static constexpr int kChannels = 2;
    static constexpr double kCoreRate = 48000.0;
    static constexpr int kCoreBlock = 4;
    static constexpr int kScopePoints = 128;
    static constexpr double kMinPulseSeconds = 0.020;       // a pulse stays "on" at least this long in MIDI
    static constexpr int kButtonVelocity = 100;
    static constexpr int kCentreNote = 60;                  // C3 in Logic: the sequencer's middle

    ModEngine();

    void prepare (double sampleRate);
    // Back to power-on. Anything still sounding is switched off at the start of the next process().
    void reset();

    void setMidiChannel (int channel1to16) { midiChannel = channel1to16; }
    void setChannel (int channel, const ModSettings&);
    void setSmoothing (bool on) { smoothing = on; }         // off only in the comparison with the firmware

    // Events for the next process() call. Offsets are in host samples and must not go backwards.
    // noteOn / noteOff return true when the note is used up (the channel sends its own notes in its place).
    bool noteOn (int note, int velocity, int midiChannelIn, int offset);
    bool noteOff (int note, int midiChannelIn, int offset);
    void button (int channel, bool down, int offset);
    void releaseAll (int offset);                           // all notes off
    void transportStarted();                                // the sequencer's next clock plays step 1
    void transportStopped();                                // releases every note and drops waiting pulses

    void process (int numSamples, MidiSink&);
    // Switches everything off (bypass): notes and pulses end, each output goes to its rest value, once.
    void bypass (MidiSink&);

    // For the check only: receives every 48 kHz output sample of each channel.
    void captureOutputs (std::vector<int16_t>* first, std::vector<int16_t>* second) { capture = { first, second }; }

    // --- what the knobs mean (also used for the numbers on the panel) ---
    static uint16_t knobToParameter (int function, int knob, float value01);
    static double envelopeSeconds (float value01);          // one envelope stage
    static double lfoHertz (float value01);
    static double preDelaySeconds (float value01);          // pulse shaper
    static double lengthSeconds (float value01);
    static double gapSeconds (float value01);
    static double randomDelaySeconds (float value01);       // pulse randomizer, without jitter
    static int pulseRepeats (float value01);
    static int sequencerNote (float value01, int snap, int scale, int key);

    // --- for the panel (safe to call from the message thread) ---
    void setScopeActive (bool on) { scopeOn.store (on); }
    bool gateIsHigh (int channel) const { return lampGate[(size_t) channel].load(); }
    int triggerCount (int channel) const { return lampCount[(size_t) channel].load(); }
    int scopeCopy (int channel, float* destination) const;  // oldest first, 0..1; returns the number of points
    int scopeSerial (int channel) const { return ch[(size_t) channel].scopeWritten.load(); }

private:
    struct Channel
    {
        upkfw::MultistageEnvelope envelope;
        upkfw::Lfo lfo;
        upkfw::BouncingBall ball;
        upkfw::MiniSequencer sequencer;
        upkfw::PulseShaper shaper;
        upkfw::PulseRandomizer randomizer;

        ModSettings s;
        std::array<float, 4> current {};
        std::array<uint16_t, 4> sent {};
        bool needsConfigure = true, ready = false;

        int holds = 0;                  // notes holding the gate
        bool buttonDown = false, previousHigh = false;
        int velocity = kButtonVelocity;
        int lastSegment = -1;

        // the 4 samples of the block being sent
        std::array<int16_t, 4> out {};
        std::array<bool, 4> rise {}, high {}, corner {};
        int step = 0;

        // what has been sent
        bool pulseOn = false, pulseOffWaiting = false, levelWasHigh = false;
        long long pulseOnAt = 0, pulseOffDue = 0;
        bool noteSounding = false;
        int notePitch = 0, noteChannel = 1;
        bool endOutputs = false;        // settings changed: switch off what is on before going on

        // panel recording
        std::array<std::atomic<float>, kScopePoints> scope {};
        std::atomic<int> scopeWritten { 0 };       // only ever goes up, so that any change can be seen
        std::atomic<int> scopeStart { 0 };         // where the present function's picture begins
        int scopeBucket = 100, scopeSamples = 0;
        float scopeExtreme = 0.5f;
    };

    enum class EventType { on, off, releaseEverything, buttonDown, buttonUp, reset };
    struct Event { int64_t time; EventType type; int trigger, hold, velocity; };

    void initFunction (int channel);
    void configure (Channel&);
    void clearGates();
    void push (int offset, EventType, int trigger = 0, int hold = 0, int velocity = 0);
    void renderBlock();
    void emit (int channel, int index, int offset, MidiSink&);
    void noteStart (int channel, int pitch, int velocity, int offset, MidiSink&);
    void noteEnd (int channel, int offset, MidiSink&);
    void pulseStart (int channel, int offset, MidiSink&);
    void pulseEnd (int channel, int offset, MidiSink&);
    void applyChanges (MidiSink&);
    void record (Channel&, int16_t);

    std::array<Channel, kChannels> ch;
    upkfw::Random random;
    CcStream stream;

    std::vector<Event> events;
    size_t nextEvent = 0;
    std::array<std::array<uint8_t, 128>, 16> heldTrigger {};    // per key: which channels it holds
    std::array<std::array<bool, 128>, 16> heldTaken {};         // per key: it was not passed on

    int midiChannel = 7, sentChannel = 7;
    bool smoothing = true, started = false, bypassed = false, clearStream = false;
    int64_t rateHz = 48000, hostTime = 0, coreTime = 0, consumed = 0;
    long long minPulse = 960;

    std::atomic<bool> scopeOn { false };
    std::array<std::atomic<bool>, kChannels> lampGate {};
    std::array<std::atomic<int>, kChannels> lampCount {};
    std::array<std::vector<int16_t>*, kChannels> capture {};
};
}
