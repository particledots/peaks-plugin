// Old sounds are unchanged: the current drum engine and a frozen copy of the 0.1.0 engine (frozen/0.1.0) are given
// the same settings and hits; every sample must be equal, at several sample rates.
#include <cstdio>
#include <memory>
#include <random>
#include <vector>

#include "upk/DrumEngine.h"
#include "upk010/DrumEngine.h"

int main()
{
    int failures = 0;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        long compared = 0, wrong = 0;
        float loudest = 0.0f;
        for (unsigned seed = 1; seed <= 24; ++seed)
        {
            auto now = std::make_unique<upk::DrumEngine>();
            auto then = std::make_unique<upk010::DrumEngine>();
            now->prepare (rate);
            then->prepare (rate);
            std::mt19937 gen (seed);
            std::uniform_real_distribution<float> any (0.0f, 1.0f);
            std::vector<float> a (256), b (256), c (256), d (256);
            for (int block = 0; block < 400; ++block)
            {
                const int n = 1 + (int) (gen() % 256);
                for (int ch = 0; ch < 2; ++ch)
                {
                    if (block == 0 || gen() % 50 == 0)
                    {
                        const int f = (int) (gen() % 4);
                        now->setFunction (ch, f);
                        then->setFunction (ch, f);
                    }
                    if (block == 0 || gen() % 10 == 0)
                    {
                        const int k = (int) (gen() % 4);
                        const float v = any (gen), level = any (gen), velocity = any (gen);
                        now->setKnob (ch, k, v);              then->setKnob (ch, k, v);
                        now->setLevel (ch, level);            then->setLevel (ch, level);
                        now->setVelocityAmount (ch, velocity); then->setVelocityAmount (ch, velocity);
                    }
                    if (gen() % 12 == 0)
                    {
                        const int at = (int) (gen() % (unsigned) n), vel = 1 + (int) (gen() % 127);
                        now->trigger (ch, at, vel);
                        then->trigger (ch, at, vel);
                    }
                }
                if (gen() % 80 == 0) { const bool split = gen() % 2 == 0; now->setSplit (split); then->setSplit (split); }
                now->process (a.data(), b.data(), n);
                then->process (c.data(), d.data(), n);
                for (int i = 0; i < n; ++i)
                {
                    if (a[(size_t) i] != c[(size_t) i] || b[(size_t) i] != d[(size_t) i]) ++wrong;
                    loudest = std::max (loudest, std::max (a[(size_t) i], b[(size_t) i]));
                    ++compared;
                }
            }
        }
        const bool ok = wrong == 0 && loudest > 0.1f;
        std::printf ("%s drums at %.0f Hz: %ld samples compared with version 0.1.0, %ld different\n", ok ? "PASS" : "FAIL", rate, compared, wrong);
        if (! ok) ++failures;
    }
    std::printf ("frozen drum comparison: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
