// The modulation engine against the firmware. The module's own dispatcher (firmware/peaks/processors.cc, untouched)
// and the plugin's engine are given the same functions, knobs, gates, resets and random seed; every output sample of
// both channels, at the module's 48 kHz, must be equal. Any difference makes the build red.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <random>
#include <vector>

#include "peaks/processors.h"
#include "stmlib/utils/random.h"

#include "upk/ModEngine.h"

namespace
{
    constexpr int kChunk = 64, kBlock = 4;

    struct NoSink : upk::MidiSink { void cc (int, int, int, int) override {} };

    const peaks::ProcessorFunction kFirmware[upk::kNumModFunctions] = {
        peaks::PROCESSOR_FUNCTION_ENVELOPE, peaks::PROCESSOR_FUNCTION_ENVELOPE, peaks::PROCESSOR_FUNCTION_LFO,
        peaks::PROCESSOR_FUNCTION_TAP_LFO, peaks::PROCESSOR_FUNCTION_BOUNCING_BALL, peaks::PROCESSOR_FUNCTION_MINI_SEQUENCER,
        peaks::PROCESSOR_FUNCTION_PULSE_SHAPER, peaks::PROCESSOR_FUNCTION_PULSE_RANDOMIZER };

    // the knob (0..1) as the module's 16-bit reading, worked out here, not by the engine
    uint16_t reading (int function, int knob, float v)
    {
        if (function == upk::kModTapLfo && knob == 0) return (uint16_t) std::lround (v * 40960.0f);
        long p = std::lround (v * 65535.0f);
        if ((function == upk::kModLfo || function == upk::kModTapLfo) && knob == 2) p = std::min (p, 65534L);
        return (uint16_t) p;
    }

    // what happens to one channel's inputs, sample by sample
    struct Inputs
    {
        std::vector<char> note, button, reset;
        explicit Inputs (int n) : note ((size_t) n, 0), button ((size_t) n, 0), reset ((size_t) n, 0) {}
        bool gate (int i) const { return note[(size_t) i] || button[(size_t) i]; }
    };

    struct Plan { int function[2]; float knob[2][4]; };

    long run (unsigned seed, int f0, int f1, bool changeFunctions, bool movingKnobs, bool clocked,
              long& compared, long& moves)
    {
        std::mt19937 gen (seed);
        std::uniform_real_distribution<float> any (0.0f, 1.0f);
        auto knobValue = [&] { const auto r = gen() % 10; return r == 0 ? 0.0f : r == 1 ? 1.0f : any (gen); };
        const int chunks = clocked ? 3000 : 1500, total = chunks * kChunk;

        std::vector<Plan> plan ((size_t) chunks);
        Plan p { { f0, f1 }, {} };
        for (auto& c : p.knob) for (auto& k : c) k = knobValue();
        std::vector<bool> changed[2] = { std::vector<bool> ((size_t) chunks), std::vector<bool> ((size_t) chunks) };
        for (int n = 0; n < chunks; ++n)
        {
            for (int c = 0; c < 2; ++c)
            {
                if (changeFunctions && n > 0 && gen() % 120 == 0)
                {
                    const int f = (int) (gen() % upk::kNumModFunctions);
                    if (f != p.function[c]) { p.function[c] = f; changed[c][(size_t) n] = true; }
                }
                if (movingKnobs && gen() % 40 == 0) p.knob[c][gen() % 4] = knobValue();
            }
            changed[0][0] = changed[1][0] = true;
            plan[(size_t) n] = p;
        }

        // gates that never overlap within a channel; some are the button, some notes
        Inputs in[2] = { Inputs (total), Inputs (total) };
        for (int c = 0; c < 2; ++c)
        {
            const int beat = 600 + (int) (gen() % 4000);
            for (int at = 8 + (int) (gen() % 50); at < total - 8;)
            {
                const int length = clocked ? beat / 4 : 1 + (int) (gen() % (gen() % 4 == 0 ? 20000 : 600));
                const bool asButton = gen() % 5 == 0;
                for (int i = at; i < std::min (total, at + length); ++i) (asButton ? in[c].button : in[c].note)[(size_t) i] = 1;
                at += clocked ? beat : length + 2 + (int) (gen() % (gen() % 4 == 0 ? 30000 : 900));
            }
        }
        // Where AD or the sequencer starts, the module needs a trigger or reset for both sides to start alike:
        // AD is given a trigger (the module would otherwise play it once by itself; the plugin does not), the
        // sequencer a reset pulse (the plugin arms one so that the first clock plays step 1).
        for (int c = 0; c < 2; ++c)
            for (int n = 0; n < chunks; ++n)
            {
                if (! changed[c][(size_t) n]) continue;
                const int at = n * kChunk, f = plan[(size_t) n].function[c];
                if (f == upk::kModAd || f == upk::kModSequencer)
                    for (int i = std::max (0, at - 4); i < std::min (total, at + 8); ++i) in[c].note[(size_t) i] = in[c].button[(size_t) i] = 0;
                if (f == upk::kModAd) for (int i = at; i < at + 4; ++i) in[c].note[(size_t) i] = 1;
                if (f == upk::kModSequencer) in[c].reset[(size_t) at] = 1;
            }
        // further reset pulses, only in blocks without a new gate
        for (int c = 0; c < 2; ++c)
            for (int b = 8; b + kBlock <= total; b += kBlock)
            {
                if (gen() % 700 != 0) continue;
                bool rising = false;
                for (int i = b; i < b + kBlock; ++i) rising = rising || (in[c].gate (i) && ! in[c].gate (i - 1));
                if (! rising) in[c].reset[(size_t) b] = 1;
            }

        // the plugin's engine
        auto engine = std::make_unique<upk::ModEngine>();
        engine->setSmoothing (false);
        engine->prepare (48000.0);
        std::vector<int16_t> ours[2];
        engine->captureOutputs (&ours[0], &ours[1]);
        NoSink sink;
        bool noteWas[2] = {}, buttonWas[2] = {};
        for (int n = 0; n < chunks; ++n)
        {
            for (int c = 0; c < 2; ++c)
            {
                upk::ModSettings s;
                s.function = plan[(size_t) n].function[c];
                for (int k = 0; k < 4; ++k) s.knob[(size_t) k] = plan[(size_t) n].knob[c][k];
                s.note = 36 + 2 * c;
                s.resetNote = s.function == upk::kModSequencer ? 60 + c : -1;
                engine->setChannel (c, s);
            }
            for (int i = 0; i < kChunk; ++i)
                for (int c = 0; c < 2; ++c)
                {
                    const size_t at = (size_t) (n * kChunk + i);
                    if (in[c].reset[at])
                    {
                        engine->noteOn (60 + c, 100, 1, i);
                        engine->noteOff (60 + c, 1, i);
                    }
                    const bool note = in[c].note[at], button = in[c].button[at];
                    if (note != noteWas[c])     { if (note) engine->noteOn (36 + 2 * c, 100, 1, i); else engine->noteOff (36 + 2 * c, 1, i); }
                    if (button != buttonWas[c]) engine->button (c, button, i);
                    noteWas[c] = note;
                    buttonWas[c] = button;
                }
            engine->process (kChunk, sink);
        }

        // the module
        peaks::Processors* module[2];
        for (int c = 0; c < 2; ++c)
        {
            module[c] = new (std::calloc (1, sizeof (peaks::Processors))) peaks::Processors();   // zeroed, as globals are
            module[c]->Init ((uint8_t) c);
        }
        stmlib::Random::Seed (0x21);
        std::vector<int16_t> theirs[2];
        peaks::GateFlags previous[2] = { 0, 0 };
        for (int b = 0; b < total; b += kBlock)
        {
            for (int c = 0; c < 2; ++c)
            {
                const int n = b / kChunk;
                if (b % kChunk == 0)
                {
                    const int f = plan[(size_t) n].function[c];
                    uint16_t q[4];
                    for (int k = 0; k < 4; ++k) q[k] = reading (f, k, plan[(size_t) n].knob[c][k]);
                    module[c]->CopyParameters (q, 4);
                    module[c]->set_control_mode (f == upk::kModAd ? peaks::CONTROL_MODE_HALF : peaks::CONTROL_MODE_FULL);
                    if (changed[c][(size_t) n]) module[c]->set_function (kFirmware[f]);
                }
            }
            for (int c = 0; c < 2; ++c)
            {
                peaks::GateFlags flags[kBlock];
                for (int i = 0; i < kBlock; ++i)
                {
                    const size_t at = (size_t) (b + i);
                    previous[c] = peaks::ExtractGateFlags (previous[c], in[c].gate (b + i));
                    int f = previous[c];
                    if (in[c].button[at]) f |= peaks::GATE_FLAG_FROM_BUTTON;
                    if (in[c].reset[at])  f |= peaks::GATE_FLAG_AUXILIARY_RISING | peaks::GATE_FLAG_AUXILIARY_HIGH;
                    flags[i] = (peaks::GateFlags) f;
                }
                int16_t out[kBlock];
                module[c]->Process (flags, out, kBlock);
                theirs[c].insert (theirs[c].end(), out, out + kBlock);
            }
        }
        for (auto* m : module) { m->~Processors(); std::free (m); }

        long wrong = 0;
        for (int c = 0; c < 2; ++c)
        {
            if (ours[c].size() != theirs[c].size()) return 1 + total;
            for (size_t i = 0; i < ours[c].size(); ++i)
            {
                if (ours[c][i] != theirs[c][i])
                {
                    if (wrong == 0)
                        std::printf ("  first difference: seed %u, channel %d, function %d, sample %zu: plugin %d, module %d\n",
                                     seed, c + 1, plan[i / kChunk].function[c], i, ours[c][i], theirs[c][i]);
                    ++wrong;
                }
                if (i > 0 && ours[c][i] != ours[c][i - 1]) ++moves;
                ++compared;
            }
        }
        return wrong;
    }
}

int main()
{
    const char* names[upk::kNumModFunctions] = { "Envelope ADSR", "Envelope AD", "LFO", "Tap LFO", "Bouncing ball",
                                                 "Mini sequencer", "Pulse shaper", "Pulse randomizer" };
    int failures = 0;
    for (int f = 0; f < upk::kNumModFunctions; ++f)
    {
        long compared = 0, wrong = 0, moves = 0;
        int runs = 0;
        unsigned seed = 1000u * (unsigned) (f + 1);
        for (int other = 0; other < upk::kNumModFunctions; ++other)     // beside every function on the other channel
            for (int i = 0; i < 4; ++i)
            {
                wrong += run (++seed, f, other, false, i >= 2, i == 1 || i == 3, compared, moves); ++runs;
                wrong += run (++seed, other, f, false, i >= 2, i == 1 || i == 3, compared, moves); ++runs;
            }
        const bool ok = wrong == 0 && moves > 1000;
        std::printf ("%s %s: %d runs, %ld samples compared with the firmware, %ld different\n", ok ? "PASS" : "FAIL", names[f], runs, compared, wrong);
        if (! ok) ++failures;
    }
    {
        long compared = 0, wrong = 0, moves = 0;
        for (unsigned seed = 20000; seed < 20080; ++seed)
            wrong += run (seed, (int) (seed % 8), (int) ((seed / 8) % 8), true, true, seed % 2 == 0, compared, moves);
        const bool ok = wrong == 0 && moves > 1000;
        std::printf ("%s changing function while running: 80 runs, %ld samples compared, %ld different\n", ok ? "PASS" : "FAIL", compared, wrong);
        if (! ok) ++failures;
    }
    std::printf ("modulation comparison: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
