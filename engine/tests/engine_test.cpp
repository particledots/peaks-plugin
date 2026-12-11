// Tests of the drum engine on its own: sample rates, block sizes, hits, silence, levels, fast changes and CPU use.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>

#include "upk/DrumEngine.h"

using upk::DrumEngine;

static int checks = 0, failures = 0;
#define CHECK(cond, ...) do { ++checks; const bool ok_ = (cond); if (! ok_) ++failures; \
    std::printf ("%s ", ok_ ? "PASS" : "FAIL"); std::printf (__VA_ARGS__); std::printf ("\n"); } while (false)

namespace
{
    const char* kNames[4] = { "Bass drum", "Snare drum", "Hi-hat", "FM drum" };

    struct Stereo { std::vector<float> l, r; };

    // Renders n samples in blocks, with hits given as (sample, channel, velocity) in time order.
    struct Hit { int at, channel, velocity; };
    Stereo render (DrumEngine& e, int n, const std::vector<Hit>& hits, int block, std::mt19937* randomBlocks = nullptr)
    {
        Stereo s { std::vector<float> ((size_t) n), std::vector<float> ((size_t) n) };
        size_t next = 0;
        for (int pos = 0; pos < n;)
        {
            int len = randomBlocks != nullptr ? 1 + (int) ((*randomBlocks)() % (unsigned) block) : block;
            len = std::min (len, n - pos);
            while (next < hits.size() && hits[next].at < pos + len)
            {
                e.trigger (hits[next].channel, hits[next].at - pos, hits[next].velocity);
                ++next;
            }
            e.process (s.l.data() + pos, s.r.data() + pos, len);
            pos += len;
        }
        return s;
    }

    float peak (const std::vector<float>& v, size_t from = 0, size_t to = (size_t) -1)
    {
        float p = 0.0f;
        for (size_t i = from; i < std::min (v.size(), to); ++i)
        {
            if (! std::isfinite (v[i])) return 1.0e9f;
            p = std::max (p, std::fabs (v[i]));
        }
        return p;
    }

    std::unique_ptr<DrumEngine> make (double rate, int f0, int f1)
    {
        auto e = std::make_unique<DrumEngine>();
        e->setFunction (0, f0);
        e->setFunction (1, f1);
        e->prepare (rate);
        return e;
    }
}

int main()
{
    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };

    // ---- Silence without hits, one sound per hit, silence afterwards (nothing can stick)
    for (int f = 0; f < 4; ++f)
    {
        auto e = make (48000.0, f, f);
        auto quiet = render (*e, 48000, {}, 256);
        CHECK (peak (quiet.l) < 0.0002f, "%s: silent until it is hit (peak %.6f)", kNames[f], peak (quiet.l));
        auto s = render (*e, 48000 * 12, { { 100, 0, 127 } }, 256);
        CHECK (peak (s.l, 100, 4800) > 0.05f, "%s: a hit makes a sound (peak %.2f)", kNames[f], peak (s.l, 100, 4800));
        CHECK (e->hitCount (0) == 1, "%s: one hit is counted once", kNames[f]);
        CHECK (peak (s.l, 48000 * 5) < 0.001f, "%s: silent again after the hit (peak %.6f)", kNames[f], peak (s.l, 48000 * 5));
        // the longest settings of every knob
        auto w = make (48000.0, f, f);
        for (int k = 0; k < 4; ++k) { w->setKnob (0, k, 1.0f); w->setKnob (1, k, 1.0f); }
        std::vector<Hit> many;
        for (int i = 0; i < 400; ++i) many.push_back ({ i * 120, i % 2, 127 });
        auto t = render (*w, 48000 * 30, many, 512);
        CHECK (peak (t.l, 48000 * 25) < 0.001f, "%s: silent after 400 fast hits with all knobs at maximum (peak %.6f)", kNames[f], peak (t.l, 48000 * 25));
        CHECK (peak (t.l) <= 1.05f, "%s: never louder than full scale (%.3f)", kNames[f], peak (t.l));
    }

    // ---- The same result whatever block size the host uses
    for (double rate : rates)
    {
        std::vector<Hit> hits;
        for (int i = 0; i < 40; ++i) hits.push_back ({ 37 + i * 1999, i % 2, 20 + (i * 13) % 108 });
        auto a = make (rate, 0, 1), b = make (rate, 0, 1), c = make (rate, 0, 1);
        const auto x = render (*a, 96000, hits, 512);
        const auto y = render (*b, 96000, hits, 1);
        std::mt19937 gen (7);
        const auto z = render (*c, 96000, hits, 700, &gen);
        CHECK (x.l == y.l && x.r == y.r && x.l == z.l && x.r == z.r, "%.0f Hz: blocks of 512, 1 and random sizes give the same sound", rate);
    }

    // ---- Other sample rates: the delay reported to Logic is true, and the sound is the 48 kHz one
    {
        auto ref = make (48000.0, 0, 0);
        const auto r48 = render (*ref, 48000, { { 1000, 0, 127 } }, 128);
        CHECK (ref->latencySamples() == 4, "48 kHz: delay of %d samples", ref->latencySamples());
        for (double rate : rates)
        {
            auto e = make (rate, 0, 0);
            const int at = (int) (rate / 48.0);
            const auto s = render (*e, (int) rate, { { at, 0, 127 } }, 128);
            // compare with the 48 kHz render at the same moments in time (after removing each one's delay)
            double worst = 0.0;
            const double d48 = ref->latencySamples() / 48000.0;
            const double dr = 4.0 / 48000.0 + (rate == 48000.0 ? 0.0 : 16.0 / 48000.0);
            for (int i = (int) (rate * 0.03); i < (int) (rate * 0.5); ++i)
            {
                const double t = i / rate - dr;                    // time on the module's clock
                const double p = (t + d48) * 48000.0;
                const int k = (int) p;
                const double fr = p - k;
                const double want = r48.l[(size_t) k] * (1.0 - fr) + r48.l[(size_t) k + 1] * fr;
                worst = std::max (worst, std::fabs (want - s.l[(size_t) i]));
            }
            CHECK (worst < 0.01, "%.0f Hz: bass drum matches the 48 kHz one (largest difference %.4f)", rate, worst);
            CHECK (std::abs (e->latencySamples() - (int) std::lround (dr * rate)) <= 1, "%.0f Hz: reported delay %d samples", rate, e->latencySamples());
        }
    }

    // ---- Velocity and level
    {
        auto loud = [] (float amount, int velocity, float level) {
            auto e = make (48000.0, 0, 0);
            e->setVelocityAmount (0, amount);
            e->setLevel (0, level);
            return peak (render (*e, 24000, { { 0, 0, velocity } }, 128).l);
        };
        const float full = loud (0.0f, 127, 1.0f);
        CHECK (std::fabs (loud (0.0f, 1, 1.0f) - full) < 0.001f, "Velocity 0 %%: soft and hard notes are the same");
        CHECK (loud (1.0f, 32, 1.0f) < 0.4f * full, "Velocity 100 %%: a soft note is much quieter");
        CHECK (std::fabs (loud (1.0f, 127, 1.0f) - full) < 0.001f, "Velocity 100 %%: the hardest note is full");
        CHECK (loud (0.5f, 127, 0.0f) < 0.0001f, "Level 0: silent");
        CHECK (loud (0.5f, 127, 0.8f) > 0.15f, "default level and velocity: clearly audible (%.2f)", loud (0.5f, 127, 0.8f));
    }

    // ---- Output: Mix puts both channels on both sides, Split puts 1 left and 2 right
    {
        auto e = make (48000.0, 0, 1);
        auto m = render (*e, 4800, { { 0, 0, 127 } }, 128);
        CHECK (m.l == m.r && peak (m.l) > 0.1f, "Mix: channel 1 is on both sides");
        e->reset();
        e->setSplit (true);
        auto one = render (*e, 4800, { { 0, 0, 127 } }, 128);
        CHECK (peak (one.l) > 0.1f && peak (one.r) < 0.0002f, "Split: channel 1 only on the left");
        e->reset();
        auto two = render (*e, 4800, { { 0, 1, 127 } }, 128);
        CHECK (peak (two.r) > 0.1f && peak (two.l) < 0.0002f, "Split: channel 2 only on the right");
    }

    // ---- Changing the function while it sounds: no jump larger than the sounds have themselves
    {
        float biggestStep = 0.0f, ownStep = 0.0f;
        for (int from = 0; from < 4; ++from)
            for (int to = 0; to < 4; ++to)
            {
                if (from == to) continue;
                auto e = make (48000.0, from, 1);
                e->setLevel (1, 0.0f);
                auto a = render (*e, 960, { { 0, 0, 127 } }, 64);
                for (size_t i = 1; i < a.l.size(); ++i) ownStep = std::max (ownStep, std::fabs (a.l[i] - a.l[i - 1]));
                e->setFunction (0, to);
                auto b = render (*e, 960, {}, 64);
                float prev = a.l.back();
                for (float v : b.l) { biggestStep = std::max (biggestStep, std::fabs (v - prev)); prev = v; }
            }
        CHECK (biggestStep <= ownStep, "changing function while sounding: largest step %.3f (the sounds' own %.3f)", biggestStep, ownStep);
        // a hit that arrives together with the change is played by the new function
        auto e = make (48000.0, 0, 1);
        e->setLevel (1, 0.0f);
        render (*e, 4800, { { 0, 0, 127 } }, 64);
        e->setFunction (0, upk::kHiHat);
        auto after = render (*e, 4800, { { 0, 0, 127 } }, 64);
        CHECK (e->hitCount (0) == 2 && peak (after.l, 200, 2000) > 0.05f && e->function (0) == upk::kHiHat,
               "a hit sent with a function change is heard on the new function");
    }

    // ---- Everything automated as fast as it can go
    {
        std::mt19937 gen (99);
        for (double rate : { 44100.0, 96000.0 })
        {
            auto e = make (rate, 0, 1);
            std::vector<float> l (64), r (64);
            float worst = 0.0f;
            for (int block = 0; block < 6000; ++block)
            {
                for (int c = 0; c < 2; ++c)
                {
                    for (int k = 0; k < 4; ++k) e->setKnob (c, k, (float) (gen() % 1001) / 1000.0f);
                    e->setLevel (c, (float) (gen() % 1001) / 1000.0f);
                    e->setVelocityAmount (c, (float) (gen() % 1001) / 1000.0f);
                    if (gen() % 50 == 0) e->setFunction (c, (int) (gen() % 4));
                    if (gen() % 10 == 0) e->trigger (c, (int) (gen() % 64), 1 + (int) (gen() % 127));
                }
                if (gen() % 100 == 0) e->setSplit (gen() % 2 == 0);
                e->process (l.data(), r.data(), 1 + (int) (gen() % 64));
                worst = std::max ({ worst, peak (l), peak (r) });
            }
            CHECK (worst <= 1.1f, "%.0f Hz: everything changing at once stays within bounds (%.3f)", rate, worst);
        }
    }

    // ---- CPU: both channels busy, panel recording on, at 96 kHz. Limit: 3 % of one core of the build machine.
    for (int f = 0; f < 4; ++f)
    {
        auto e = make (96000.0, f, f);
        e->setScopeActive (true);
        std::vector<float> l (128), r (128);
        double best = 1.0e9;
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            const int blocks = 96000 * 10 / 128;
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b)
            {
                if (b % 40 == 0) { e->trigger (0, 0, 100); e->trigger (1, 64, 100); }
                if (b % 3 == 0) e->setKnob (0, 0, (float) (b % 100) / 100.0f);
                e->process (l.data(), r.data(), 128);
            }
            const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            best = std::min (best, secs / 10.0 * 100.0);
        }
        std::printf ("CPU %s on both channels at 96 kHz: %.2f %% of one core\n", kNames[f], best);
        CHECK (best < 3.0, "%s: CPU %.2f %% is under the 3 %% limit", kNames[f], best);
    }

    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
