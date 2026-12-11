// Behaviour of the modulation engine as MIDI: what goes out, when, and that nothing sticks.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <random>
#include <vector>

#include "upk/ModEngine.h"
#include "upk/Scales.h"

using namespace upk;

static int checks = 0, failures = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL "); std::printf (__VA_ARGS__); \
    std::printf (" (line %d)\n", __LINE__); } else { std::printf ("PASS "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (false)

struct Message { long long at; int channel, number, value; bool isNote; };

// Collects everything sent and keeps the running state: values of the 14-bit pairs, pulses and sounding notes.
struct Recorder : MidiSink
{
    long long base = 0;
    int block = 0;
    std::vector<Message> all;
    bool inRange = true, ordered = true;
    int coarse[2] = { 0, 0 };
    std::map<std::pair<int, int>, int> notes;       // (channel, pitch) -> times on

    void cc (int offset, int channel, int number, int value) override
    {
        inRange = inRange && offset >= 0 && offset < block && channel >= 1 && channel <= 16 && value >= 0 && value <= 127;
        all.push_back ({ base + offset, channel, number, value, false });
    }
    void note (int offset, int channel, int pitch, int velocity) override
    {
        inRange = inRange && offset >= 0 && offset < block && pitch >= 0 && pitch <= 127 && velocity >= 0 && velocity <= 127;
        all.push_back ({ base + offset, channel, pitch, velocity, true });
        auto& n = notes[{ channel, pitch }];
        if (velocity > 0) { ordered = ordered && n == 0; ++n; }
        else { ordered = ordered && n == 1; n = 0; }
    }
    int sounding() const { int n = 0; for (const auto& e : notes) n += e.second; return n; }

    // the 14-bit values of a channel's output, in order, with their times
    std::vector<std::pair<long long, int>> values (int c) const
    {
        std::vector<std::pair<long long, int>> v;
        int high = 0;
        for (const auto& m : all)
        {
            if (m.isNote) continue;
            if (m.number == kModCoarseCc[c]) high = m.value;
            if (m.number == kModFineCc[c]) v.push_back ({ m.at, high * 128 + m.value });
        }
        return v;
    }
    int last (int c) const { const auto v = values (c); return v.empty() ? -1 : v.back().second; }
    int lastCc (int number) const { for (auto i = all.rbegin(); i != all.rend(); ++i) if (! i->isNote && i->number == number) return i->value; return -1; }
    std::vector<Message> noteOns() const { std::vector<Message> v; for (const auto& m : all) if (m.isNote && m.value > 0) v.push_back (m); return v; }
};

struct Rig
{
    std::unique_ptr<ModEngine> e = std::make_unique<ModEngine>();
    Recorder r;
    ModSettings s[2];
    double rate;
    explicit Rig (double sampleRate = 48000.0) : rate (sampleRate)
    {
        e->prepare (sampleRate);
        s[0].function = kModLfo;  s[0].knob = { 0.55f, 0.10f, 0.50f, 0.50f };
        s[1].function = kModAdsr; s[1].knob = { 0.10f, 0.40f, 0.50f, 0.45f };
        s[1].outNote = 38;
    }
    void apply() { for (int c = 0; c < 2; ++c) e->setChannel (c, s[c]); }
    void block (int n)
    {
        apply();
        r.block = n;
        e->process (n, r);
        r.base += n;
    }
    void run (double seconds, int n = 256) { for (long long left = (long long) (seconds * rate); left > 0; left -= n) block ((int) std::min<long long> (n, left)); }
    bool on (int note, int offset = 0, int velocity = 100) { apply(); return e->noteOn (note, velocity, 1, offset); }
    bool off (int note, int offset = 0) { return e->noteOff (note, 1, offset); }
};

static void testDefaults()
{
    Rig g;
    g.run (2.0);
    const auto lfo = g.r.values (0);
    const auto env = g.r.values (1);
    int top = 0, bottom = 16383;
    for (const auto& v : lfo) { top = std::max (top, v.second); bottom = std::min (bottom, v.second); }
    CHECK (g.r.inRange && lfo.size() > 100 && top > 16200 && bottom < 200, "first load: channel 1's LFO sweeps the whole CC range (%d..%d, %d values)", bottom, top, (int) lfo.size());
    CHECK (env.size() == 1 && env[0].second == 0, "first load: channel 2's envelope rests at 0 and says so once");
    bool only = true;
    for (const auto& m : g.r.all) only = only && ! m.isNote && m.channel == 7 && (m.number == 14 || m.number == 46 || m.number == 15 || m.number == 47);
    CHECK (only, "first load: only CC 14+46 and 15+47 on MIDI channel 7");
    long long closest = 1 << 30;
    for (size_t i = 1; i < lfo.size(); ++i) closest = std::min (closest, lfo[i].first - lfo[i - 1].first);
    CHECK (closest >= 288, "values are at least 6 ms apart (closest %lld samples)", closest);
}

static void testLfoSpeed()
{
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Rig g (rate);
        g.s[0].knob[0] = 0.5f;
        g.run (20.0, 128);
        const auto v = g.r.values (0);
        long long first = -1, last = -1;
        int cycles = -1;
        for (size_t i = 1; i < v.size(); ++i)
            if (v[i - 1].second < 8192 && v[i].second >= 8192)
            {
                if (first < 0) first = v[i].first;
                last = v[i].first;
                ++cycles;
            }
        const double hz = cycles / ((double) (last - first) / rate), want = ModEngine::lfoHertz (0.5f);
        CHECK (std::fabs (hz / want - 1.0) < 0.01, "%.0f Hz: the LFO runs at %.3f Hz, the panel says %.3f Hz", rate, hz, want);
    }
}

static void testBlockSizes()
{
    auto play = [] (int mode)
    {
        Rig g;
        g.s[1].knob = { 0.4f, 0.4f, 0.5f, 0.4f };
        std::mt19937 gen (5);
        std::vector<int16_t> a, b;
        g.e->captureOutputs (&a, &b);
        long long done = 0;
        while (done < 96000)
        {
            int n = mode == 0 ? 512 : mode == 1 ? 1 : 1 + (int) (gen() % 700);
            n = (int) std::min<long long> (n, 96000 - done);
            for (long long at : { 1000LL, 30000LL, 60000LL })
                if (at >= done && at < done + n) g.on (60, (int) (at - done));
            for (long long at : { 20000LL, 50000LL, 80000LL })
                if (at >= done && at < done + n) g.off (60, (int) (at - done));
            g.block (n);
            done += n;
        }
        a.resize (95000); b.resize (95000);
        a.insert (a.end(), b.begin(), b.end());
        return a;
    };
    const auto x = play (0);
    CHECK (x == play (1) && x == play (2), "blocks of 512, 1 and random sizes give the same outputs");
}

static void testEnvelope()
{
    Rig g;
    g.run (0.1);
    g.on (60);
    g.run (1.0);
    auto v = g.r.values (1);
    int top = 0;
    for (const auto& m : v) top = std::max (top, m.second);
    CHECK (top == 16383, "attack reaches the very top (%d)", top);
    CHECK (std::abs (g.r.last (1) - 8191) < 40, "a held note stays at Sustain (%d)", g.r.last (1));
    g.run (1.0);
    CHECK (std::abs (g.r.last (1) - 8191) < 40, "and still does a second later");
    g.off (60);
    g.run (3.0);
    CHECK (g.r.last (1) == 0, "released: it ends on exactly 0");

    g.on (60); g.run (1.0);
    g.on (64); g.run (0.002);       // a second note while the first is held
    g.run (0.05);
    int again = 0;
    for (const auto& m : g.r.values (1)) if (m.first >= g.r.base - 2496) again = std::max (again, m.second);
    CHECK (again == 16383, "a new note restarts the envelope (%d)", again);
    g.off (60); g.run (1.0);
    CHECK (g.r.last (1) > 7000, "it stays up while any note is held");
    g.off (64); g.run (3.0);
    CHECK (g.r.last (1) == 0, "and falls when the last one is released");

    g.on (60); g.on (60); g.run (0.5); g.off (60); g.run (3.0);
    CHECK (g.r.last (1) == 0, "the same key twice, released once: not stuck");

    g.on (60); g.run (0.5);
    g.e->releaseAll (0); g.run (3.0);
    CHECK (g.r.last (1) == 0, "All Notes Off releases it");
    g.on (60); g.run (0.5);
    g.apply(); g.e->transportStopped(); g.run (3.0);
    CHECK (g.r.last (1) == 0, "Stop releases it");
    g.on (60); g.run (0.5);
    g.e->bypass (g.r);
    CHECK (g.r.last (1) == 0 && g.r.last (0) == 8192, "bypass: the envelope goes to 0 and the LFO to its middle");
    const size_t size = g.r.all.size();
    g.e->bypass (g.r);
    CHECK (g.r.all.size() == size, "bypass says it only once");
    g.run (2.0);
    CHECK (g.r.last (1) == 0 && g.r.values (0).back().second != 8192, "after bypass the envelope rests and the LFO runs again");

    Rig fresh;
    fresh.s[1].function = kModAd;
    fresh.run (3.0);
    CHECK (fresh.r.values (1).size() == 1 && fresh.r.last (1) == 0, "choosing Envelope (AD) does not play it by itself");
    fresh.on (60); fresh.off (60, 1); fresh.run (3.0);
    int peak = 0;
    for (const auto& m : fresh.r.values (1)) peak = std::max (peak, m.second);
    CHECK (peak == 16383 && fresh.r.last (1) == 0, "AD plays once for a short note, up and back to 0");

    // trigger note: only that one counts
    Rig only;
    only.s[1].note = 48;
    only.on (60); only.run (0.5);
    CHECK (only.r.values (1).size() == 1, "with a trigger note chosen, other notes do nothing");
    only.on (48); only.run (0.5);
    CHECK (only.r.last (1) > 7000, "and that note plays it");

    // the button
    Rig press;
    press.apply(); press.e->button (1, true, 0); press.run (1.0);
    CHECK (press.r.last (1) > 7000, "holding the button holds the envelope");
    press.e->button (1, false, 0); press.run (3.0);
    CHECK (press.r.last (1) == 0, "letting go releases it");
}

static void testSequencer()
{
    auto make = [] (int sendAs)
    {
        auto g = std::make_unique<Rig>();
        g->s[0].function = kModSequencer;
        g->s[0].knob = { 0.5f, 0.5f + 4.0f / 48.0f, 0.5f + 7.0f / 48.0f, 0.5f + 12.0f / 48.0f };
        g->s[0].sendAs = sendAs;
        g->s[1].note = 90;                                   // channel 2 stays out of the way
        return g;
    };
    auto clock = [] (Rig& g, int times) { for (int i = 0; i < times; ++i) { g.on (50); g.run (0.1); g.off (50); g.run (0.1); } };
    auto pitches = [] (const Rig& g) { std::vector<int> p; for (const auto& m : g.r.noteOns()) p.push_back (m.number); return p; };
    {
        auto g = make (kSendNote);
        const bool taken = g->on (50);
        g->run (0.1);
        const bool takenOff = g->off (50);
        CHECK (taken && takenOff, "a sequencer that sends notes uses up the notes that clock it");
        g->run (0.1);
        clock (*g, 5);
        CHECK (pitches (*g) == std::vector<int> ({ 60, 64, 67, 72, 60, 64 }), "notes: step 1 first, then 2, 3, 4 and round again");
        CHECK (g->r.sounding() == 0 && g->r.ordered, "each note ends when the clocking note does");
        CHECK (g->r.values (0).empty(), "Send as notes: no CC for this channel");
    }
    {
        auto g = make (kSendCc);
        const bool taken = g->on (50);
        g->run (0.1);
        CHECK (! taken && ! g->off (50), "Send as CC: notes are passed on");
        clock (*g, 1);
        const int step2 = toFourteenBit ((0.5 + 4.0 / 48.0));     // step 2's knob, as a share of the CC range
        CHECK (g->r.noteOns().empty() && std::abs (g->r.last (0) - step2) < 4, "Send as CC: the step's level goes out, no notes (%d, knob %d)", g->r.last (0), step2);
    }
    {
        auto g = make (kSendBoth);
        g->on (50); g->run (0.1);
        CHECK (g->r.noteOns().size() == 1 && ! g->r.values (0).empty(), "Send as both: a note and the CC");
        g->e->transportStopped(); g->run (0.1);
        CHECK (g->r.sounding() == 0, "Stop ends the note");
        g->on (50); g->run (0.1); g->e->bypass (g->r);
        CHECK (g->r.sounding() == 0, "bypass ends the note");
        g->on (50); g->run (0.1);
        g->s[0].function = kModLfo; g->run (0.1);
        CHECK (g->r.sounding() == 0 && g->r.ordered, "changing the function ends the note");
    }
    {
        auto g = make (kSendNote);
        g->s[0].resetNote = 30;
        clock (*g, 2);
        g->on (30); g->run (0.05); g->off (30);
        clock (*g, 2);
        CHECK (pitches (*g) == std::vector<int> ({ 60, 64, 60, 64 }), "the reset note sends it back to step 1 and does not clock");
        g->e->transportStarted();
        clock (*g, 1);
        CHECK (pitches (*g).back() == 60, "pressing Play starts again at step 1");
        g->r.all.clear(); g->r.notes.clear();
        g->s[0].resetNote = -1;
        g->on (50, 0); g->on (52, 100); g->run (0.1); g->off (50); g->run (0.1);
        CHECK (g->r.sounding() == 1, "overlapping notes: each clocks, the last note sounds on");
        g->off (52); g->run (0.1);
        CHECK (g->r.sounding() == 0 && g->r.ordered, "and ends when all are released");
        g->s[0].outNote = 40;
        g->on (50); g->run (0.1); g->s[0].sendAs = kSendCc; g->run (0.1);
        CHECK (g->r.sounding() == 0 && g->r.ordered, "switching Send as to CC ends the note");
    }
    {   // pitch: range, snap, scale, key
        CHECK (ModEngine::sequencerNote (0.0f, 0, 0, 0) == 36 && ModEngine::sequencerNote (0.5f, 0, 0, 0) == 60
               && ModEngine::sequencerNote (1.0f, 0, 0, 0) == 84, "steps span C1 to C5, middle C3");
        bool steps = true, inScale = true;
        for (int i = 0; i <= 1000; ++i)
        {
            const int s = ModEngine::sequencerNote ((float) i / 1000.0f, 2, 0, 0) - 60;
            steps = steps && (s % 12 == 0 || (s + 24) % 12 == 5 || (s + 24) % 12 == 7);
            for (int scale = 1; scale <= scales::kNumScales; ++scale)
                for (int key : { 0, 3, 11 })
                    for (int snap = 0; snap < 3; ++snap)
                    {
                        const int n = ModEngine::sequencerNote ((float) i / 1000.0f, snap, scale, key);
                        inScale = inScale && ((scales::maskFor (scale) >> (((n - key) % 12 + 12) % 12)) & 1) != 0 && n >= 36 && n <= 84;
                    }
        }
        CHECK (steps, "Pitch Snap Steps lands on octaves and fifths");
        CHECK (inScale, "with a scale, every note is in that scale and key (28 scales, all snaps)");
    }
}

static void testPulses()
{
    {
        Rig g;
        g.s[0].function = kModShaper;
        g.s[0].knob = { 0.5f, 0.5f, 0.5f, 0.0f };
        g.s[0].sendAs = kSendCc;
        g.run (0.1);
        g.on (50, 0); g.off (50, 100);
        g.run (8.0);
        std::vector<Message> p;
        for (const auto& m : g.r.all) if (! m.isNote && m.number == 85) p.push_back (m);
        const long long start = (long long) (0.1 * 48000);
        CHECK (p.size() == 2 && p[0].value == 127 && p[1].value == 0, "pulse shaper: one note, one pulse on CC 85");
        if (p.size() == 2)
        {
            const double delay = (double) (p[0].at - start) / 48000.0, length = (double) (p[1].at - p[0].at) / 48000.0;
            CHECK (std::fabs (delay - ModEngine::preDelaySeconds (0.5f)) < 0.01, "pre-delay %.3f s, the panel says %.3f s", delay, ModEngine::preDelaySeconds (0.5f));
            CHECK (std::fabs (length - ModEngine::lengthSeconds (0.5f)) < 0.01, "length %.3f s, the panel says %.3f s", length, ModEngine::lengthSeconds (0.5f));
        }
    }
    {
        Rig g;
        g.s[0].function = kModShaper;
        g.s[0].knob = { 0.0f, 0.0f, 0.5f, 1.0f };            // shortest pulses, 7 repeats, well apart
        g.s[0].sendAs = kSendNote;
        CHECK (g.on (50), "a pulse channel that sends notes uses up its trigger notes");
        g.off (50, 100);
        g.run (5.0);
        const auto ons = g.r.noteOns();
        long long shortest = 1 << 30;
        for (size_t i = 0; i < g.r.all.size(); ++i)
            if (g.r.all[i].isNote && g.r.all[i].value > 0)
                for (size_t j = i + 1; j < g.r.all.size(); ++j)
                    if (g.r.all[j].isNote && g.r.all[j].value == 0) { shortest = std::min (shortest, g.r.all[j].at - g.r.all[i].at); break; }
        CHECK (ons.size() == (size_t) (1 + ModEngine::pulseRepeats (1.0f)) && ons[0].number == 36, "1 pulse and %d repeats, on the output note (%d notes)", ModEngine::pulseRepeats (1.0f), (int) ons.size());
        CHECK (shortest >= 960, "even a 0.5 ms pulse lasts 20 ms as a note (unless the next one comes sooner) (shortest %lld samples)", shortest);
        CHECK (g.r.sounding() == 0 && g.r.ordered, "no note left on");
    }
    {
        Rig g;
        g.s[0].function = kModRandomizer;
        g.s[0].knob = { 1.0f, 1.0f, 0.2f, 0.0f };            // accept all, repeat for ever
        g.s[0].sendAs = kSendBoth;
        g.on (50); g.off (50, 10);
        g.run (5.0);
        const size_t n = g.r.noteOns().size();
        CHECK (n > 20, "randomizer at Repeat 100%% keeps going (%d pulses)", (int) n);
        g.e->transportStopped(); g.run (3.0);
        const size_t after = g.r.noteOns().size();
        g.run (2.0);
        CHECK (g.r.noteOns().size() == after && g.r.sounding() == 0 && g.r.lastCc (85) == 0, "Stop drops the waiting pulses; nothing left on");
        g.on (50); g.off (50, 10); g.run (2.0); g.e->bypass (g.r);
        CHECK (g.r.sounding() == 0 && g.r.lastCc (85) == 0, "bypass, too");
    }
    {
        Rig g;
        g.s[0].function = kModRandomizer;
        g.s[0].knob = { 0.0f, 0.0f, 0.2f, 0.0f };            // accept nothing
        g.s[0].sendAs = kSendNote;
        for (int i = 0; i < 50; ++i) { g.on (50); g.run (0.02); g.off (50); g.run (0.02); }
        CHECK (g.r.noteOns().size() <= 1, "randomizer at Accept 0%% lets nothing through");
    }
}

static void testChannelAndReset()
{
    Rig g;
    g.on (60); g.run (1.0);
    g.e->setMidiChannel (9);
    g.r.all.clear();
    g.run (0.5);
    bool zeroed = false, moved = false;
    for (const auto& m : g.r.all)
    {
        if (m.channel == 7 && m.number == 47 && m.value == 0) zeroed = true;
        if (m.channel == 9) moved = true;
    }
    CHECK (zeroed && moved, "changing MIDI channel: 0 on the old channel, then everything on the new");

    Rig n;
    n.s[0].function = kModSequencer; n.s[0].sendAs = kSendNote;
    n.on (50); n.run (0.1);
    n.e->reset();
    n.r.base = 0;
    n.run (0.1);
    CHECK (n.r.sounding() == 0 && n.r.ordered, "after Logic resets the plugin the note is switched off");
}

// random settings, notes, stops and bypasses: afterwards nothing is left on
static void testNothingSticks()
{
    for (unsigned seed = 1; seed <= 12; ++seed)
    {
        Rig g (seed % 2 == 0 ? 44100.0 : 96000.0);
        std::mt19937 gen (seed);
        std::uniform_real_distribution<float> any (0.0f, 1.0f);
        bool down[2] = {};
        for (int block = 0; block < 4000; ++block)
        {
            const int n = 1 + (int) (gen() % 600);
            for (int c = 0; c < 2; ++c)
            {
                auto& s = g.s[c];
                if (gen() % 60 == 0) s.function = (int) (gen() % kNumModFunctions);
                if (gen() % 5 == 0) s.knob[gen() % 4] = any (gen);
                if (gen() % 80 == 0) s.sendAs = (int) (gen() % 3);
                if (gen() % 80 == 0) s.outNote = 36 + (int) (gen() % 3);
                if (gen() % 80 == 0) s.note = (int) (gen() % 4) - 1;
                if (gen() % 80 == 0) s.resetNote = (int) (gen() % 4) - 1;
            }
            if (gen() % 300 == 0) g.e->setMidiChannel (1 + (int) (gen() % 3));
            g.apply();
            for (int c = 0; c < 2; ++c)
                if (gen() % 40 == 0) { down[c] = ! down[c]; g.e->button (c, down[c], 0); }
            std::vector<int> offsets;
            for (int i = (int) (gen() % 4); i > 0; --i) offsets.push_back ((int) (gen() % (unsigned) n));
            std::sort (offsets.begin(), offsets.end());
            for (int at : offsets)
            {
                const int note = (int) (gen() % 5);
                if (gen() % 2 == 0) g.e->noteOn (note, 1 + (int) (gen() % 127), 1 + (int) (gen() % 2), at);
                else                g.e->noteOff (note, 1 + (int) (gen() % 2), at);
            }
            if (gen() % 200 == 0) g.e->transportStopped();
            if (gen() % 200 == 0) g.e->transportStarted();
            if (gen() % 400 == 0) { g.r.block = 1; g.e->bypass (g.r); }
            if (gen() % 900 == 0) { g.e->reset(); }
            g.r.block = n;
            g.e->process (n, g.r);
            g.r.base += n;
        }
        g.r.block = 1;
        g.e->bypass (g.r);
        const bool ok = g.r.inRange && g.r.ordered && g.r.sounding() == 0 && g.r.lastCc (85) <= 0 && g.r.lastCc (86) <= 0;
        CHECK (ok, "stuck test %u: %d messages, in range %d, notes paired %d, left sounding %d, pulses %d %d", seed, (int) g.r.all.size(),
               g.r.inRange, g.r.ordered, g.r.sounding(), g.r.lastCc (85), g.r.lastCc (86));
    }
}

static void testCpu()
{
    const char* names[] = { "Envelope ADSR", "Envelope AD", "LFO", "Tap LFO", "Bouncing ball", "Mini sequencer", "Pulse shaper", "Pulse randomizer" };
    for (int f = 0; f < kNumModFunctions; ++f)
    {
        double best = 1.0e9;
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            Rig g (96000.0);
            for (auto& s : g.s) { s.function = f; s.knob = { 0.8f, 0.9f, 0.7f, 0.9f }; s.sendAs = kSendBoth; }
            g.e->setScopeActive (true);
            g.r.all.reserve (1 << 20);
            const auto t0 = std::chrono::steady_clock::now();
            for (int block = 0; block < 15000; ++block)             // 10 s of 64-sample blocks
            {
                if (block % 100 == 0) g.on (60);
                if (block % 100 == 50) g.off (60);
                g.block (64);
            }
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10.0 * 100.0);
        }
        CHECK (best < 1.0, "%s: CPU %.2f %% on both channels at 96 kHz is under the 1 %% limit", names[f], best);
    }
}

int main()
{
    testDefaults();
    testLfoSpeed();
    testBlockSizes();
    testEnvelope();
    testSequencer();
    testPulses();
    testChannelAndReset();
    testNothingSticks();
    testCpu();
    std::printf ("modulation tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
