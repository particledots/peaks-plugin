// Unofficial Peaks Mod: the modulation engine. Copyright (c) 2026 particledots. MIT licence, see LICENSE.
#include "upk/ModEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "upk/Scales.h"
#include "upk/fw/dsp.h"
#include "upk/fw/resources.h"

namespace upk
{
namespace
{
    constexpr uint32_t kSeed = 0x21;                    // the firmware's start value
    constexpr float kSmooth = 0.008f;                   // knob glide: one step per block, about 10 ms
    constexpr int kUnipolarTop = 32767;                 // envelope and ball: 0..32767
    constexpr int kBipolarTop = 20480;                  // LFO and sequencer: -20480..20480

    // the module's output as 0..1
    float unit (int function, int16_t v)
    {
        float u;
        if (function == kModLfo || function == kModTapLfo || function == kModSequencer)
            u = (float) (v + kBipolarTop) / (float) (2 * kBipolarTop);
        else if (modIsPulse (function))
            u = v > kBipolarTop / 2 ? 1.0f : 0.0f;
        else
            u = (float) v / (float) kUnipolarTop;
        return std::min (1.0f, std::max (0.0f, u));
    }

    // the value an output rests at
    int rest14 (int function) { return function == kModLfo || function == kModTapLfo || function == kModSequencer ? 8192 : 0; }

    double pulseSeconds (uint16_t index)                // the pulse processors count once per block of 4
    {
        return (double) upkfw::Interpolate88 (upkfw::lut_delay_times, index) / (ModEngine::kCoreRate / ModEngine::kCoreBlock);
    }
}

// ------------------------------------------------------------------------------------------------ knobs

uint16_t ModEngine::knobToParameter (int function, int knob, float value01)
{
    const float v = std::min (1.0f, std::max (0.0f, value01));
    // Tap LFO's Level stops at the normal LFO's level (40960), which is the full CC range.
    if (function == kModTapLfo && knob == 0) return (uint16_t) std::lround (v * 40960.0f);
    long p = std::lround (v * 65535.0f);
    // At exactly 65535 the firmware's triangle LFO freezes (a quirk no real knob reaches).
    if ((function == kModLfo || function == kModTapLfo) && knob == 2) p = std::min (p, 65534L);
    return (uint16_t) p;
}

double ModEngine::envelopeSeconds (float v)
{
    const uint32_t inc = upkfw::lut_env_increments[knobToParameter (kModAdsr, 0, v) >> 8];
    return inc == 0 ? 0.0 : std::ceil (4294967296.0 / (double) inc) / kCoreRate;
}

double ModEngine::lfoHertz (float v)
{
    const uint16_t rate = knobToParameter (kModLfo, 0, v);
    const int32_t a = (int32_t) upkfw::lut_lfo_increments[rate >> 8];
    const int32_t b = (int32_t) upkfw::lut_lfo_increments[(rate >> 8) + 1];
    const uint32_t inc = (uint32_t) (a + (((b - a) >> 1) * (rate & 0xff) >> 7));
    return (double) inc * kCoreRate / 4294967296.0;
}

double ModEngine::preDelaySeconds (float v) { return pulseSeconds (knobToParameter (kModShaper, 0, v)); }
double ModEngine::lengthSeconds (float v)   { return pulseSeconds ((uint16_t) (knobToParameter (kModShaper, 1, v) >> 1)); }
double ModEngine::gapSeconds (float v)      { return pulseSeconds ((uint16_t) (knobToParameter (kModShaper, 2, v) >> 1)); }
int ModEngine::pulseRepeats (float v)       { return knobToParameter (kModShaper, 3, v) >> 13; }

double ModEngine::randomDelaySeconds (float v)
{
    const int average = knobToParameter (kModRandomizer, 2, v) >> 1;
    return pulseSeconds ((uint16_t) std::min (0xffff, 2 * average));
}

int ModEngine::sequencerNote (float value01, int snap, int scale, int key)
{
    static constexpr int kSteps[] = { -24, -19, -12, -7, 0, 7, 12, 19, 24 };    // octaves and fifths
    const float offset = std::min (1.0f, std::max (0.0f, value01)) * 48.0f - 24.0f;
    const int mask = scales::maskFor (scale);
    auto nearest = [&] (bool stepsOnly, int& best)
    {
        float bestDistance = 1.0e9f;
        auto consider = [&] (int o)
        {
            if (mask != 0 && ((mask >> (((kCentreNote + o - key) % 12 + 12) % 12)) & 1) == 0) return;
            const float d = std::fabs ((float) o - offset);
            if (d < bestDistance - 1.0e-4f || (std::fabs (d - bestDistance) <= 1.0e-4f && std::abs (o) < std::abs (best)))
            {
                bestDistance = d;
                best = o;
            }
        };
        if (stepsOnly) for (int o : kSteps) consider (o);
        else           for (int o = -24; o <= 24; ++o) consider (o);
        return bestDistance < 1.0e8f;
    };
    int best = 0;
    if (! nearest (snap == 2, best)) nearest (false, best);     // no octave or fifth is in the scale
    return kCentreNote + best;
}

// ------------------------------------------------------------------------------------------------ set-up

ModEngine::ModEngine()
{
    events.reserve (4096);
    for (int c = 0; c < kChannels; ++c)
    {
        auto& v = ch[(size_t) c];
        v.lfo.set_random (&random);
        v.randomizer.set_random (&random);
        stream.setLane (c, kModCoarseCc[c], kModFineCc[c]);
        v.envelope.Init();
        v.lfo.Init();
        v.ball.Init();
        v.sequencer.Init();
        v.shaper.Init();
        v.randomizer.Init();
        v.s.function = c == 0 ? kModLfo : kModAdsr;
        v.s.outNote = c == 0 ? 36 : 38;
    }
    random.Seed (kSeed);
    prepare (kCoreRate);
}

void ModEngine::prepare (double sampleRate)
{
    rateHz = std::max<int64_t> (8000, (int64_t) std::llround (sampleRate));
    stream.prepare ((double) rateHz);
    minPulse = (long long) std::ceil (kMinPulseSeconds * (double) rateHz - 1.0e-9);
    reset();
}

void ModEngine::clearGates()
{
    events.clear();
    nextEvent = 0;
    for (auto& a : heldTrigger) a.fill (0);
    for (auto& a : heldTaken) a.fill (false);
    for (auto& v : ch)
    {
        v.holds = 0;
        v.buttonDown = false;
        v.previousHigh = false;
    }
}

void ModEngine::reset()
{
    clearGates();
    random.Seed (kSeed);
    hostTime = coreTime = consumed = 0;
    for (int c = 0; c < kChannels; ++c)
    {
        auto& v = ch[(size_t) c];
        v.endOutputs = true;
        v.pulseOffWaiting = false;
        v.levelWasHigh = false;
        v.out.fill (0);
        lampGate[(size_t) c].store (false);
        if (v.ready) initFunction (c);
    }
    clearStream = true;
    started = false;
}

void ModEngine::initFunction (int c)
{
    auto& v = ch[(size_t) c];
    const int f = v.s.function;
    // as the module's set_function: Tap LFO keeps the LFO's state, every other function starts its processor afresh
    v.lfo.set_sync (f == kModTapLfo);
    switch (f)
    {
        case kModAdsr: case kModAd: v.envelope.Init(); break;
        case kModLfo:               v.lfo.Init(); break;
        case kModTapLfo:            break;
        case kModBall:              v.ball.Init(); break;
        case kModSequencer:         v.sequencer.Init(); break;
        case kModShaper:            v.shaper.Init(); break;
        case kModRandomizer:        v.randomizer.Init(); break;
        default: break;
    }
    v.current = v.s.knob;
    v.needsConfigure = true;
    configure (v);
    if (f == kModAd) v.envelope.Rest();                     // choosing AD does not play it
    if (f == kModSequencer) v.sequencer.ResetAtNextClock(); // the first clock plays step 1
    v.lastSegment = v.envelope.segment();
    v.scopeSamples = 0;
}

void ModEngine::configure (Channel& v)
{
    const int f = v.s.function;
    uint16_t p[4];
    for (int k = 0; k < 4; ++k) p[k] = knobToParameter (f, k, v.current[(size_t) k]);
    if (! v.needsConfigure && std::equal (p, p + 4, v.sent.begin())) return;
    std::copy (p, p + 4, v.sent.begin());
    v.needsConfigure = false;
    const auto full = upkfw::CONTROL_MODE_FULL;
    switch (f)
    {
        case kModAdsr:       v.envelope.Configure (p, full); break;
        case kModAd:         v.envelope.Configure (p, upkfw::CONTROL_MODE_HALF); break;
        case kModLfo:
        case kModTapLfo:     v.lfo.Configure (p, full); break;
        case kModBall:       v.ball.Configure (p, full); break;
        case kModSequencer:  v.sequencer.Configure (p, full); break;
        case kModShaper:     v.shaper.Configure (p, full); break;
        case kModRandomizer: v.randomizer.Configure (p, full); break;
        default: break;
    }
}

void ModEngine::setChannel (int c, const ModSettings& next)
{
    auto& v = ch[(size_t) c];
    const bool newFunction = ! v.ready || next.function != v.s.function;
    const bool newOutputs = next.sendAs != v.s.sendAs || next.outNote != v.s.outNote;
    v.s = next;
    v.s.function = std::min<int> (kNumModFunctions - 1, std::max (0, next.function));
    if (newFunction)
    {
        v.ready = true;
        v.endOutputs = true;
        v.levelWasHigh = false;
        v.out.fill (0);
        // history of the picture belongs to the old function
        const int mark = v.scopeWritten.load() + 1;
        v.scopeStart.store (mark);
        v.scopeWritten.store (mark);
        initFunction (c);
    }
    else if (newOutputs)
        v.endOutputs = true;
}

// ------------------------------------------------------------------------------------------------ events

void ModEngine::push (int offset, EventType type, int trigger, int hold, int velocity)
{
    const int64_t time = (hostTime + std::max (0, offset)) * (int64_t) kCoreRate / rateHz;
    if (events.size() >= events.capacity() && nextEvent > 0)
    {
        events.erase (events.begin(), events.begin() + (std::ptrdiff_t) nextEvent);
        nextEvent = 0;
    }
    events.push_back ({ time, type, trigger, hold, velocity });
}

bool ModEngine::noteOn (int note, int velocity, int midiChannelIn, int offset)
{
    if (note < 0 || note > 127 || midiChannelIn < 1 || midiChannelIn > 16) return false;
    if (velocity <= 0) return noteOff (note, midiChannelIn, offset);
    int trigger = 0, reset = 0;
    bool taken = false;
    for (int c = 0; c < kChannels; ++c)
    {
        const auto& s = ch[(size_t) c].s;
        const bool isReset = s.function == kModSequencer && s.resetNote == note;
        const bool isTrigger = ! isReset && (s.note < 0 || s.note == note);
        if (isReset) reset |= 1 << c;
        if (isTrigger) trigger |= 1 << c;
        if ((isReset || isTrigger) && modSendsNotes (s.function, s.sendAs)) taken = true;
    }
    auto& held = heldTrigger[(size_t) midiChannelIn - 1][(size_t) note];
    auto& wasTaken = heldTaken[(size_t) midiChannelIn - 1][(size_t) note];
    taken = taken || wasTaken;
    wasTaken = taken;
    if (reset != 0) push (offset, EventType::reset, reset);
    if (trigger != 0)
    {
        push (offset, EventType::on, trigger, trigger & ~held, velocity);
        held = (uint8_t) (held | trigger);
    }
    return taken;
}

bool ModEngine::noteOff (int note, int midiChannelIn, int offset)
{
    if (note < 0 || note > 127 || midiChannelIn < 1 || midiChannelIn > 16) return false;
    auto& held = heldTrigger[(size_t) midiChannelIn - 1][(size_t) note];
    auto& taken = heldTaken[(size_t) midiChannelIn - 1][(size_t) note];
    if (held != 0) push (offset, EventType::off, 0, held);
    held = 0;
    const bool was = taken;
    taken = false;
    return was;
}

void ModEngine::button (int c, bool down, int offset)
{
    push (offset, down ? EventType::buttonDown : EventType::buttonUp, 1 << c, 0, kButtonVelocity);
}

void ModEngine::releaseAll (int offset)
{
    for (auto& a : heldTrigger) a.fill (0);
    for (auto& a : heldTaken) a.fill (false);
    push (offset, EventType::releaseEverything);
}

void ModEngine::transportStarted()
{
    for (auto& v : ch) v.sequencer.ResetAtNextClock();
}

void ModEngine::transportStopped()
{
    releaseAll (0);
    for (int c = 0; c < kChannels; ++c)
        if (modIsPulse (ch[(size_t) c].s.function)) initFunction (c);
}

// ------------------------------------------------------------------------------------------------ the module

void ModEngine::renderBlock()
{
    std::array<std::array<upkfw::GateFlags, 4>, kChannels> flags {};
    for (auto& v : ch)
    {
        if (smoothing && started)
            for (size_t k = 0; k < 4; ++k)
            {
                const float d = v.s.knob[k] - v.current[k];
                v.current[k] = std::fabs (d) < 0.0005f ? v.s.knob[k] : v.current[k] + d * kSmooth * 4.0f;
            }
        else
            v.current = v.s.knob;
    }
    started = true;

    for (int i = 0; i < kCoreBlock; ++i)
    {
        std::array<bool, kChannels> rose {};
        while (nextEvent < events.size() && events[nextEvent].time <= coreTime + i)
        {
            const Event e = events[nextEvent++];
            for (int c = 0; c < kChannels; ++c)
            {
                auto& v = ch[(size_t) c];
                const int bit = 1 << c;
                switch (e.type)
                {
                    case EventType::on:
                        if (e.hold & bit) ++v.holds;
                        if (e.trigger & bit) { rose[(size_t) c] = true; v.velocity = e.velocity; }
                        break;
                    case EventType::off:
                        if (e.hold & bit) v.holds = std::max (0, v.holds - 1);
                        break;
                    case EventType::releaseEverything:
                        v.holds = 0;
                        v.buttonDown = false;
                        break;
                    case EventType::buttonDown:
                        if ((e.trigger & bit) && ! v.buttonDown) { v.buttonDown = true; rose[(size_t) c] = true; v.velocity = e.velocity; }
                        break;
                    case EventType::buttonUp:
                        if (e.trigger & bit) v.buttonDown = false;
                        break;
                    case EventType::reset:
                        if (e.trigger & bit) v.sequencer.ResetAtNextClock();
                        break;
                }
            }
        }
        for (int c = 0; c < kChannels; ++c)
        {
            auto& v = ch[(size_t) c];
            const bool high = rose[(size_t) c] || v.holds > 0 || v.buttonDown;
            unsigned f = upkfw::GATE_FLAG_LOW;
            if (rose[(size_t) c])   f = upkfw::GATE_FLAG_RISING | upkfw::GATE_FLAG_HIGH;    // a new note restarts
            else if (high)          f = upkfw::GATE_FLAG_HIGH;
            else if (v.previousHigh) f = upkfw::GATE_FLAG_FALLING;
            if (v.buttonDown) f |= upkfw::GATE_FLAG_FROM_BUTTON;
            flags[(size_t) c][(size_t) i] = (upkfw::GateFlags) f;
            v.previousHigh = high;
            v.rise[(size_t) i] = rose[(size_t) c];
            v.high[(size_t) i] = high;
            if (rose[(size_t) c]) lampCount[(size_t) c].fetch_add (1);
        }
    }
    if (nextEvent == events.size()) { events.clear(); nextEvent = 0; }

    for (int c = 0; c < kChannels; ++c)         // channel 1 then channel 2: they share the random generator
    {
        auto& v = ch[(size_t) c];
        configure (v);
        v.corner.fill (false);
        const upkfw::GateFlags* g = flags[(size_t) c].data();
        int16_t* out = v.out.data();
        switch (v.s.function)
        {
            case kModAdsr:
            case kModAd:
                for (int i = 0; i < kCoreBlock; ++i)    // one at a time (same result), to mark where each stage ends
                {
                    v.envelope.Process (g + i, out + i, 1);
                    v.corner[(size_t) i] = v.envelope.segment() != v.lastSegment;
                    v.lastSegment = v.envelope.segment();
                }
                break;
            case kModLfo:
            case kModTapLfo:     v.lfo.Process (g, out, kCoreBlock); break;
            case kModBall:       v.ball.Process (g, out, kCoreBlock); break;
            case kModSequencer:  v.sequencer.Process (g, out, kCoreBlock); v.step = v.sequencer.step(); break;
            case kModShaper:     v.shaper.Process (g, out, kCoreBlock); break;
            case kModRandomizer: v.randomizer.Process (g, out, kCoreBlock); break;
            default: v.out.fill (0); break;
        }
        lampGate[(size_t) c].store (v.high[3]);
        if (capture[(size_t) c] != nullptr) capture[(size_t) c]->insert (capture[(size_t) c]->end(), v.out.begin(), v.out.end());
        if (scopeOn.load (std::memory_order_relaxed))
            for (int i = 0; i < kCoreBlock; ++i) record (v, v.out[(size_t) i]);
    }
    coreTime += kCoreBlock;
}

// The panel's picture: one point per bucket of samples, the bucket sized so the picture spans a useful time.
void ModEngine::record (Channel& v, int16_t sample)
{
    if (v.scopeSamples == 0)
    {
        double seconds = 3.0;
        if (v.s.function == kModLfo) seconds = std::min (8.0, std::max (0.05, 2.0 / lfoHertz (v.s.knob[0])));
        else if (modIsPulse (v.s.function)) seconds = 2.0;
        v.scopeBucket = std::max (1, (int) (seconds * kCoreRate / kScopePoints));
        v.scopeExtreme = unit (v.s.function, sample);
    }
    else
    {
        const float u = unit (v.s.function, sample);
        if (modIsPulse (v.s.function)) v.scopeExtreme = std::max (v.scopeExtreme, u);   // short pulses stay visible
        else v.scopeExtreme = u;
    }
    if (++v.scopeSamples >= v.scopeBucket)
    {
        const int n = v.scopeWritten.load (std::memory_order_relaxed);
        v.scope[(size_t) (n % kScopePoints)].store (v.scopeExtreme, std::memory_order_relaxed);
        v.scopeWritten.store (n + 1);
        v.scopeSamples = 0;
    }
}

int ModEngine::scopeCopy (int c, float* destination) const
{
    const auto& v = ch[(size_t) c];
    const int written = v.scopeWritten.load();
    const int n = std::max (0, std::min (written - v.scopeStart.load(), kScopePoints));
    for (int i = 0; i < n; ++i)
        destination[i] = v.scope[(size_t) ((written - n + i) % kScopePoints)].load (std::memory_order_relaxed);
    return n;
}

// ------------------------------------------------------------------------------------------------ MIDI out

void ModEngine::noteStart (int c, int pitch, int velocity, int offset, MidiSink& sink)
{
    noteEnd (c, offset, sink);
    auto& v = ch[(size_t) c];
    const auto& other = ch[(size_t) (1 - c)];
    if (other.noteSounding && other.notePitch == pitch && other.noteChannel == sentChannel)
        sink.note (offset, sentChannel, pitch, 0);                  // both channels use this note: strike it again
    sink.note (offset, sentChannel, pitch, std::min (127, std::max (1, velocity)));
    v.noteSounding = true;
    v.notePitch = pitch;
    v.noteChannel = sentChannel;
}

void ModEngine::noteEnd (int c, int offset, MidiSink& sink)
{
    auto& v = ch[(size_t) c];
    if (! v.noteSounding) return;
    v.noteSounding = false;
    const auto& other = ch[(size_t) (1 - c)];
    if (other.noteSounding && other.notePitch == v.notePitch && other.noteChannel == v.noteChannel) return;
    sink.note (offset, v.noteChannel, v.notePitch, 0);
}

void ModEngine::pulseStart (int c, int offset, MidiSink& sink)
{
    auto& v = ch[(size_t) c];
    if (v.pulseOn) pulseEnd (c, offset, sink);                       // a new pulse inside the minimum length
    v.pulseOn = true;
    v.pulseOnAt = hostTime + offset;
    v.pulseOffWaiting = false;
    if (modSendsCc (v.s.function, v.s.sendAs)) sink.cc (offset, sentChannel, kModPulseCc[c], 127);
    if (modSendsNotes (v.s.function, v.s.sendAs)) noteStart (c, v.s.outNote, v.velocity, offset, sink);
}

void ModEngine::pulseEnd (int c, int offset, MidiSink& sink)
{
    auto& v = ch[(size_t) c];
    v.pulseOffWaiting = false;
    if (! v.pulseOn) return;
    v.pulseOn = false;
    if (modSendsCc (v.s.function, v.s.sendAs)) sink.cc (offset, sentChannel, kModPulseCc[c], 0);
    noteEnd (c, offset, sink);
}

// Before a block: a changed MIDI channel, function or output setting switches off what is on, the old way.
void ModEngine::applyChanges (MidiSink& sink)
{
    const bool moved = midiChannel != sentChannel;
    for (int c = 0; c < kChannels; ++c)
    {
        auto& v = ch[(size_t) c];
        if (moved || v.endOutputs)
        {
            if (v.pulseOn)
            {
                v.pulseOn = false;
                sink.cc (0, sentChannel, kModPulseCc[c], 0);        // harmless if only a note was sent
            }
            v.pulseOffWaiting = false;
            v.levelWasHigh = false;
            noteEnd (c, 0, sink);
            v.endOutputs = false;
        }
    }
    if (moved)
    {
        stream.moveChannel (sentChannel, 0, sink);
        sentChannel = midiChannel;
    }
    if (clearStream)
    {
        stream.forget();
        clearStream = false;
    }
    for (int c = 0; c < kChannels; ++c)
    {
        const auto& s = ch[(size_t) c].s;
        stream.setEnabled (c, modSendsCc (s.function, s.sendAs) && ! modIsPulse (s.function), hostTime, 0);
    }
}

void ModEngine::emit (int c, int i, int offset, MidiSink& sink)
{
    auto& v = ch[(size_t) c];
    const long long now = hostTime + offset;
    const int f = v.s.function;
    if (v.pulseOffWaiting && now >= v.pulseOffDue) pulseEnd (c, offset, sink);

    if (modIsPulse (f))
    {
        const bool high = v.out[(size_t) i] > kBipolarTop / 2;
        if (high && ! v.levelWasHigh) pulseStart (c, offset, sink);
        else if (! high && v.levelWasHigh && v.pulseOn)
        {
            v.pulseOffWaiting = true;
            v.pulseOffDue = std::max (now, v.pulseOnAt + minPulse);
            if (now >= v.pulseOffDue) pulseEnd (c, offset, sink);
        }
        v.levelWasHigh = high;
        return;
    }
    if (modSendsCc (f, v.s.sendAs))
        stream.consider (c, now, offset, toFourteenBit ((double) unit (f, v.out[(size_t) i])), v.corner[(size_t) i]);
    if (f == kModSequencer && modSendsNotes (f, v.s.sendAs))
    {
        if (v.rise[(size_t) i])
            noteStart (c, sequencerNote (v.s.knob[(size_t) (v.step & 3)], v.s.snap, v.s.scale, v.s.key), v.velocity, offset, sink);
        else if (! v.high[(size_t) i])
            noteEnd (c, offset, sink);
    }
}

void ModEngine::process (int numSamples, MidiSink& sink)
{
    if (numSamples <= 0) return;
    bypassed = false;
    applyChanges (sink);
    for (;;)
    {
        // the host sample at which core sample 'consumed' happens
        const int64_t at = (consumed * rateHz + (int64_t) kCoreRate - 1) / (int64_t) kCoreRate - hostTime;
        if (at >= numSamples) break;
        if (consumed == coreTime) renderBlock();
        const int offset = (int) std::max<int64_t> (0, at);
        const int i = (int) (consumed - (coreTime - kCoreBlock));
        for (int c = 0; c < kChannels; ++c) emit (c, i, offset, sink);
        ++consumed;
    }
    stream.flush (sentChannel, sink);
    hostTime += numSamples;
}

void ModEngine::bypass (MidiSink& sink)
{
    if (bypassed) return;
    bypassed = true;
    applyChanges (sink);
    for (int c = 0; c < kChannels; ++c)
    {
        pulseEnd (c, 0, sink);
        noteEnd (c, 0, sink);
        const auto& s = ch[(size_t) c].s;
        if (stream.isEnabled (c) && stream.lastSent (c) >= 0)
            stream.force (c, hostTime, 0, rest14 (s.function));
    }
    stream.flush (sentChannel, sink);
    clearGates();
    for (int c = 0; c < kChannels; ++c)
    {
        auto& v = ch[(size_t) c];
        v.levelWasHigh = false;
        lampGate[(size_t) c].store (false);
        // the envelope, ball and pulses start again from rest
        if (v.s.function != kModLfo && v.s.function != kModTapLfo && v.s.function != kModSequencer && v.ready)
        {
            initFunction (c);
            v.out.fill (0);
        }
    }
    // events after this are timed from where the module stopped
    consumed = coreTime;
    hostTime = coreTime * rateHz / (int64_t) kCoreRate;
    clearStream = true;
}
}
