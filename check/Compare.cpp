// The comparison with the firmware. The untouched firmware files (check/firmware) and the plugin's engine are given the
// same knob positions, the same hits and the same random seed; every output sample must be equal. Any difference makes
// the build red.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <random>
#include <vector>

#include "peaks/drums/bass_drum.h"
#include "peaks/drums/fm_drum.h"
#include "peaks/drums/high_hat.h"
#include "peaks/drums/snare_drum.h"
#include "stmlib/utils/random.h"

#include "upk/DrumEngine.h"

namespace
{
    // One channel of the module, with the original classes. Zeroed memory first, as the module's global variables are.
    struct Voice
    {
        peaks::BassDrum bass;
        peaks::SnareDrum snare;
        peaks::HighHat hat;
        peaks::FmDrum fm;
        int function = 0;
        uint16_t knobs[4] = { 32768, 32768, 32768, 32768 };

        void powerOn (int index) { bass.Init(); snare.Init(); fm.Init(); fm.set_sd_range (index == 1); hat.Init(); }
        void init()
        {
            if (function == 0) bass.Init(); else if (function == 1) snare.Init();
            else if (function == 2) hat.Init(); else fm.Init();
        }
        void configure()
        {
            uint16_t p[4] = { knobs[0], knobs[1], knobs[2], knobs[3] };
            if (function == 0) bass.Configure (p, peaks::CONTROL_MODE_FULL);
            else if (function == 1) snare.Configure (p, peaks::CONTROL_MODE_FULL);
            else if (function == 2) hat.Configure (p, peaks::CONTROL_MODE_FULL);
            else fm.Configure (p, peaks::CONTROL_MODE_FULL);
        }
        void process (const peaks::GateFlags* f, int16_t* out)
        {
            if (function == 0) bass.Process (f, out, 4); else if (function == 1) snare.Process (f, out, 4);
            else if (function == 2) hat.Process (f, out, 4); else fm.Process (f, out, 4);
        }
    };

    Voice* newVoice()
    {
        void* memory = std::calloc (1, sizeof (Voice));
        return new (memory) Voice();
    }

    struct Setting { int function[2]; float knob[2][4]; };

    // One run: 'calls' blocks of 64 samples, settings possibly changing between blocks, hits at random samples.
    long run (unsigned seed, int first0, int first1, bool changeKnobs, bool changeFunctions, long& compared, int& loud)
    {
        constexpr int B = 64, calls = 750;
        std::mt19937 gen (seed);
        auto knobValue = [&] () -> float {
            const unsigned r = gen() % 10;
            if (r == 0) return 0.0f;
            if (r == 1) return 1.0f;
            if (r == 2) return 0.5f;
            return (float) (gen() % 100001) / 100000.0f;
        };

        std::vector<Setting> settings ((size_t) calls + 1);
        Setting s {};
        s.function[0] = first0; s.function[1] = first1;
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) s.knob[c][k] = knobValue();
        for (auto& out : settings)
        {
            if (changeKnobs && gen() % 20 == 0) s.knob[gen() % 2][gen() % 4] = knobValue();
            if (changeFunctions && gen() % 90 == 0) s.function[gen() % 2] = (int) (gen() % 4);
            out = s;
        }
        std::vector<uint8_t> hit[2];
        for (auto& h : hit)
        {
            h.assign ((size_t) (calls * B), 0);
            for (size_t n = gen() % 200; n < h.size(); n += 1 + gen() % 9000) h[n] = 1;
        }

        upk::DrumEngine engine;
        engine.setSmoothing (false);
        engine.setSplit (true);
        std::vector<float> l ((size_t) (calls * B)), r ((size_t) (calls * B));
        for (int c = 0; c < 2; ++c) { engine.setVelocityAmount (c, 0.0f); engine.setLevel (c, 1.0f); }
        for (int c = 0; c < 2; ++c) engine.setFunction (c, settings[0].function[c]);
        engine.reset();
        for (int call = 0; call < calls; ++call)
        {
            for (int c = 0; c < 2; ++c)
            {
                engine.setFunction (c, settings[(size_t) call].function[c]);
                for (int k = 0; k < 4; ++k) engine.setKnob (c, k, settings[(size_t) call].knob[c][k]);
                for (int i = 0; i < B; ++i)
                    if (hit[c][(size_t) (call * B + i)]) engine.trigger (c, i, 127);
            }
            engine.process (l.data() + call * B, r.data() + call * B, B);
        }

        // the module
        stmlib::Random::Seed (0x21);
        Voice* v[2] = { newVoice(), newVoice() };
        for (int c = 0; c < 2; ++c) { v[c]->powerOn (c); v[c]->function = settings[0].function[c]; }
        long wrong = 0;
        bool firstBlock = true;
        for (int b = 0; b + 4 <= calls * B - 4; b += 4)
        {
            const auto& now = settings[(size_t) ((b + 4) / B)];
            int16_t out[2][4];
            for (int c = 0; c < 2; ++c)
            {
                bool changed = firstBlock;
                if (now.function[c] != v[c]->function || firstBlock) { v[c]->function = now.function[c]; v[c]->init(); changed = true; }
                for (int k = 0; k < 4; ++k)
                {
                    const uint16_t w = (uint16_t) std::lround (now.knob[c][k] * 65535.0f);
                    if (w != v[c]->knobs[k]) { v[c]->knobs[k] = w; changed = true; }
                }
                if (changed) v[c]->configure();
                peaks::GateFlags flags[4];
                for (int i = 0; i < 4; ++i)
                    flags[i] = hit[c][(size_t) (b + i)] ? (peaks::GATE_FLAG_RISING | peaks::GATE_FLAG_HIGH) : peaks::GATE_FLAG_LOW;
                v[c]->process (flags, out[c]);
            }
            firstBlock = false;
            for (int i = 0; i < 4; ++i)
            {
                const float a = (float) out[0][i] / 32768.0f * upk::DrumEngine::kOutputTrim;
                const float z = (float) out[1][i] / 32768.0f * upk::DrumEngine::kOutputTrim;
                const size_t n = (size_t) (b + i + 4);       // the plugin is 4 samples behind at 48 kHz
                if (l[n] != a || r[n] != z)
                {
                    if (wrong == 0) std::printf ("  first difference: seed %u, sample %zu: plugin %f %f, module %f %f\n", seed, n, l[n], r[n], a, z);
                    ++wrong;
                }
                if (std::abs ((int) out[0][i]) > 1000 || std::abs ((int) out[1][i]) > 1000) ++loud;
                ++compared;
            }
        }
        for (auto* p : v) { p->~Voice(); std::free (p); }
        return wrong;
    }
}

int main()
{
    const char* names[4] = { "Bass drum", "Snare drum", "Hi-hat", "FM drum" };
    int failures = 0;
    for (int f = 0; f < 4; ++f)
    {
        long compared = 0, wrong = 0;
        int loud = 0, runs = 0;
        unsigned seed = 1000u * (unsigned) (f + 1);
        for (int other = 0; other < 4; ++other)          // beside every function on the other channel
            for (int i = 0; i < 12; ++i)
            {
                wrong += run (++seed, f, other, i >= 4, false, compared, loud); ++runs;
                wrong += run (++seed, other, f, i >= 4, false, compared, loud); ++runs;
            }
        const bool ok = wrong == 0 && loud > 10000;
        std::printf ("%s %s: %d runs, %ld samples compared with the firmware, %ld different\n", ok ? "PASS" : "FAIL", names[f], runs, compared, wrong);
        if (! ok) ++failures;
    }
    {
        long compared = 0, wrong = 0;
        int loud = 0;
        for (unsigned seed = 9000; seed < 9060; ++seed)
            wrong += run (seed, (int) (seed % 4), (int) ((seed / 4) % 4), true, true, compared, loud);
        const bool ok = wrong == 0 && loud > 10000;
        std::printf ("%s changing function while running: 60 runs, %ld samples compared, %ld different\n", ok ? "PASS" : "FAIL", compared, wrong);
        if (! ok) ++failures;
    }
    std::printf ("firmware comparison: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
