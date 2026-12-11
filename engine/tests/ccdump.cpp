// Writes the engine's real MIDI stream as text, for the mapper test:  <sample> <channel> <cc> <value>
//                                                                    note <sample> <channel> <pitch> <velocity>
// Scene "values": LFO on channel 1, envelope on channel 2, notes held and released.
// Scene "pulses": pulse shaper on channel 1 and mini sequencer on channel 2, both sending notes and CC.
#include <cstdio>
#include <cstring>
#include <memory>

#include "upk/ModEngine.h"

namespace
{
    struct Print : upk::MidiSink
    {
        long long base = 0;
        void cc (int offset, int channel, int number, int value) override { std::printf ("%lld %d %d %d\n", base + offset, channel, number, value); }
        void note (int offset, int channel, int pitch, int velocity) override { std::printf ("note %lld %d %d %d\n", base + offset, channel, pitch, velocity); }
    };
}

int main (int argc, char** argv)
{
    const bool pulses = argc > 1 && std::strcmp (argv[1], "pulses") == 0;
    auto engine = std::make_unique<upk::ModEngine>();
    engine->prepare (48000.0);
    upk::ModSettings a, b;
    a.function = pulses ? upk::kModShaper : upk::kModLfo;
    a.knob = pulses ? std::array<float, 4> { 0.2f, 0.3f, 0.5f, 0.6f } : std::array<float, 4> { 0.55f, 0.10f, 0.5f, 0.5f };
    a.sendAs = upk::kSendBoth;
    b.function = pulses ? upk::kModSequencer : upk::kModAdsr;
    b.knob = pulses ? std::array<float, 4> { 0.2f, 0.4f, 0.6f, 0.8f } : std::array<float, 4> { 0.1f, 0.4f, 0.5f, 0.45f };
    b.sendAs = upk::kSendBoth;
    Print sink;
    constexpr int block = 256;
    for (int n = 0; n < 48000 * 20 / block; ++n)
    {
        engine->setChannel (0, a);
        engine->setChannel (1, b);
        if (n % 200 == 10 && n < 48000 * 15 / block) engine->noteOn (60, 100, 1, 3);
        if (n % 200 == 120) engine->noteOff (60, 1, 3);
        if (n == 48000 * 18 / block) engine->transportStopped();
        engine->process (block, sink);
        sink.base += block;
    }
    return 0;
}
