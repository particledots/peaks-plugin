// UpkCheck: tests of both plugins without a host. It runs the plugins' own source files.
//
//   1. The control lists match the stored copies (golden/layout-*.txt): nothing renamed, reordered or removed.
//   2. Saved projects of every earlier version (golden/state-*.xml) restore every control.
//   3. Notes: they play the right channel at the right moment, once per note; releases change nothing.
//   4. Buttons, bypass, stop: one hit per press; nothing can stick.
//   5. Unofficial Peaks Mod: MIDI in, CC and notes out, pass-through, buttons, bypass, Stop, saved projects.
//   6. Everything automated at once: no bad numbers, no overload, nothing left on.
//   7. The panels: title inside its ornaments at five sizes (measured in the drawn pixels), every text fits and none
//      touches another or a control, no controls overlap, the fixed artwork is stored, the live update is light.
//
// "--snapshot <folder>" writes pictures of the panels. "--write-golden" writes missing golden files (never overwrites).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>

#include "DrumsProcessor.h"
#include "ModProcessor.h"
#include "Panel.h"

static int checks = 0, failures = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL "); std::printf (__VA_ARGS__); \
    std::printf (" (line %d)\n", __LINE__); } else { std::printf ("PASS "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (false)

using upk::params::id;
using upk::params::knobId;

// ------------------------------------------------------------------------------------------------ helpers

static void set (UpkProcessor& p, const juce::String& paramId, float realValue)
{
    auto* prm = p.state().getParameter (paramId);
    jassert (prm != nullptr);
    prm->setValueNotifyingHost (prm->convertTo0to1 (realValue));
}

struct Audio { std::vector<float> l, r; };

struct Note { int at, note, velocity; bool on; };

// Runs the instrument for n samples in blocks, with notes at given samples.
static Audio play (DrumsProcessor& p, int n, const std::vector<Note>& notes = {}, int block = 256)
{
    Audio out;
    juce::AudioBuffer<float> buffer (2, block);
    size_t next = 0;
    for (int pos = 0; pos < n; pos += block)
    {
        const int len = juce::jmin (block, n - pos);
        buffer.setSize (2, len, false, false, true);
        for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (buffer.getWritePointer (c), 0.7f, len);   // rubbish to be overwritten
        juce::MidiBuffer midi;
        for (; next < notes.size() && notes[next].at < pos + len; ++next)
        {
            const auto& e = notes[next];
            midi.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.velocity)
                                : juce::MidiMessage::noteOff (1, e.note), e.at - pos);
        }
        p.processBlock (buffer, midi);
        out.l.insert (out.l.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + len);
        out.r.insert (out.r.end(), buffer.getReadPointer (1), buffer.getReadPointer (1) + len);
    }
    return out;
}

static float peak (const std::vector<float>& v, size_t from = 0, size_t to = (size_t) -1)
{
    float p = 0.0f;
    for (size_t i = from; i < juce::jmin (v.size(), to); ++i)
    {
        if (! std::isfinite (v[i])) return 1.0e9f;
        p = juce::jmax (p, std::fabs (v[i]));
    }
    return p;
}

static int firstSound (const std::vector<float>& v)
{
    for (size_t i = 0; i < v.size(); ++i)
        if (std::fabs (v[i]) > 0.002f) return (int) i;
    return -1;
}

static std::unique_ptr<DrumsProcessor> makeDrums (double rate = 48000.0)
{
    auto p = std::make_unique<DrumsProcessor>();
    p->setPlayConfigDetails (0, 2, rate, 256);
    p->prepareToPlay (rate, 256);
    return p;
}

// ------------------------------------------------------------------------------------------------ 1, 2: control list, projects

static juce::String dumpLayout (UpkProcessor& proc)
{
    juce::String s;
    int index = 0;
    for (auto* p : proc.getParameters())
    {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (p);
        const auto range = r->getNormalisableRange();
        s << index++ << " " << r->getParameterID() << " v" << r->getVersionHint() << " | " << r->getName (64)
          << " | range " << range.start << ".." << range.end << " step " << range.interval
          << " | default " << juce::String (r->convertFrom0to1 (r->getDefaultValue()), 3);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (r)) s << " | choices " << c->choices.joinIntoString (", ");
        if (dynamic_cast<juce::AudioParameterBool*> (r) != nullptr) s << " | switch";
        s << "\n";
    }
    return s;
}

static void testControlList (UpkProcessor& proc, const juce::File& dir, const char* name, int expected, bool write)
{
    const auto now = dumpLayout (proc);
    const auto file = dir.getChildFile (juce::String ("layout-0.1.0-") + name + ".txt");
    if (write && ! file.existsAsFile()) file.replaceWithText (now, false, false, "\n");
    const auto then = file.loadFileAsString().replace ("\r\n", "\n");
    CHECK (proc.getParameters().size() >= expected, "%s: %d controls", name, proc.getParameters().size());
    CHECK (file.existsAsFile() && now.startsWith (then) && then.isNotEmpty(),
           "%s: the control list of 0.1.0 is unchanged (new controls may only be added at the end)", name);
}

static void testOldProjects (const juce::File& dir, const char* name, std::function<std::unique_ptr<UpkProcessor>()> make, bool write)
{
    if (write)
    {
        const auto file = dir.getChildFile (juce::String ("state-") + UPK_VERSION + "-" + name + ".xml");
        if (! file.existsAsFile())
        {
            auto p = make();
            std::mt19937 gen (11);
            for (auto* prm : p->getParameters())
            {
                auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm);
                if (dynamic_cast<juce::AudioParameterBool*> (r) != nullptr) continue;
                r->setValueNotifyingHost (r->convertTo0to1 (r->convertFrom0to1 ((float) (gen() % 1000) / 999.0f)));
            }
            p->setZoom (3);
            juce::MemoryBlock block;
            p->getStateInformation (block);
            const auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize());
            file.replaceWithText (xml->toString(), false, false, "\n");
        }
    }
    int found = 0;
    for (const auto& file : dir.findChildFiles (juce::File::findFiles, false, juce::String ("state-*-") + name + ".xml"))
    {
        ++found;
        const auto xml = juce::parseXML (file);
        auto p = make();
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*xml, block);
        p->setStateInformation (block.getData(), (int) block.getSize());
        int wrong = 0, compared = 0;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        {
            ++compared;
            const float have = p->value (e->getStringAttribute ("id"));
            if (std::fabs (have - (float) e->getDoubleAttribute ("value")) > 0.01f) ++wrong;
        }
        CHECK (compared == p->getParameters().size() && wrong == 0, "%s: a project saved with %s restores all %d controls",
               name, file.getFileName().toRawUTF8(), compared);
        CHECK (p->zoom() == 3, "%s: the panel size is restored", name);
    }
    CHECK (found > 0, "%s: there is a stored project to test", name);
}

// ------------------------------------------------------------------------------------------------ 3: notes

static void testNotes()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        auto p = makeDrums (rate);
        const int at = 1234, latency = p->getLatencySamples();
        const auto a = play (*p, (int) rate / 2, { { at, 36, 100, true } });
        const int onset = firstSound (a.l);
        CHECK (onset >= at && onset <= at + latency + (int) (rate / 1000.0), "%.0f Hz: a note at sample %d sounds at %d (reported delay %d)", rate, at, onset, latency);
    }
    {
        auto p = makeDrums();
        set (*p, "outputMode", 1);
        p->prepareToPlay (48000.0, 256);
        auto one = play (*p, 24000, { { 10, 36, 100, true } });
        CHECK (peak (one.l) > 0.1f && peak (one.r) < 0.001f, "note C1 plays channel 1");
        play (*p, 48000 * 3);
        auto two = play (*p, 24000, { { 10, 38, 100, true } });
        CHECK (peak (two.r) > 0.1f && peak (two.l) < 0.001f, "note D1 plays channel 2");
        play (*p, 48000 * 3);
        auto none = play (*p, 24000, { { 10, 37, 100, true } });
        CHECK (peak (none.l) < 0.001f && peak (none.r) < 0.001f, "other notes play nothing");
        set (*p, id (1, "Note"), 36);
        auto both = play (*p, 24000, { { 10, 36, 100, true } });
        CHECK (peak (both.l) > 0.1f && peak (both.r) > 0.1f, "two channels on the same note play together");
    }
    {   // held and released notes sound the same: a drum plays once per note
        auto a = makeDrums(), b = makeDrums(), c = makeDrums();
        const auto held = play (*a, 96000, { { 100, 36, 90, true } });
        const auto released = play (*b, 96000, { { 100, 36, 90, true }, { 200, 36, 0, false } });
        const auto zero = play (*c, 96000, { { 100, 36, 90, true }, { 200, 36, 0, true } });
        CHECK (held.l == released.l && held.l == zero.l, "holding or releasing a note changes nothing");
        CHECK (a->getEngine().hitCount (0) == 1 && c->getEngine().hitCount (0) == 1, "one note, one hit");
        CHECK (peak (held.l, 48000 * 3 / 2) < 0.002f, "a held note does not sustain the drum");
    }
    {   // all-notes-off and sustain messages do no harm
        auto p = makeDrums();
        juce::AudioBuffer<float> buffer (2, 256);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0);
        midi.addEvent (juce::MidiMessage::allNotesOff (1), 100);
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 101);
        p->processBlock (buffer, midi);
        CHECK (midi.isEmpty(), "the instrument sends no MIDI");
        const auto after = play (*p, 48000 * 4);
        CHECK (peak (after.l, 48000 * 3) < 0.001f, "silent after stop");
    }
}

// ------------------------------------------------------------------------------------------------ 4: buttons, bypass, stuck notes

static void testButtonsAndStops()
{
    {
        auto p = makeDrums();
        std::unique_ptr<juce::AudioProcessorEditor> e (p->createEditorAndMakeActive());
        auto* editor = dynamic_cast<UpkEditor*> (e.get());
        auto& button = editor->getPanel().button (0);
        button.press();
        const auto held = play (*p, 48000);
        CHECK (peak (held.l, 0, 4800) > 0.1f && p->getEngine().hitCount (0) == 1, "holding the button: one hit");
        button.release();
        play (*p, 48000);
        CHECK (p->getEngine().hitCount (0) == 1 && p->value (id (0, "Button")) < 0.5f, "releasing it adds no hit");
        button.press(); play (*p, 4800); button.release(); play (*p, 4800); button.press(); play (*p, 4800);
        CHECK (p->getEngine().hitCount (0) == 3, "each press is one hit");
        p->editorBeingDeleted (e.get());
        e.reset();
        CHECK (p->value (id (0, "Button")) < 0.5f, "closing the window while the button is held lets go of it");
    }
    {
        auto p = makeDrums();
        set (*p, id (0, "Button"), 1.0f);
        juce::MemoryBlock block;
        p->getStateInformation (block);
        auto q = makeDrums();
        q->setStateInformation (block.getData(), (int) block.getSize());
        const auto a = play (*q, 4800);
        CHECK (q->getEngine().hitCount (0) == 0 && peak (a.l) < 0.001f, "loading a project saved with a button down plays nothing");
    }
    {
        auto p = makeDrums();
        play (*p, 512, { { 0, 36, 127, true } });
        juce::AudioBuffer<float> buffer (2, 512);
        juce::FloatVectorOperations::fill (buffer.getWritePointer (0), 0.5f, 512);
        juce::FloatVectorOperations::fill (buffer.getWritePointer (1), 0.5f, 512);
        juce::MidiBuffer midi;
        p->processBlockBypassed (buffer, midi);
        CHECK (buffer.getMagnitude (0, 512) == 0.0f, "bypass is silent");
        const auto after = play (*p, 4800);
        CHECK (peak (after.l) < 0.001f, "the old sound does not come back after bypass");
    }
    {   // random notes, releases, buttons, bypass and function changes: it ends in silence
        auto p = makeDrums();
        std::mt19937 gen (4242);
        juce::AudioBuffer<float> buffer (2, 128);
        float worst = 0.0f;
        for (int b = 0; b < 20000; ++b)
        {
            juce::MidiBuffer midi;
            for (int k = (int) (gen() % 4); k > 0; --k)
            {
                const int note = 34 + (int) (gen() % 7), at = (int) (gen() % 128);
                if (gen() % 2 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) (1 + gen() % 127)), at);
                else                midi.addEvent (juce::MidiMessage::noteOff (1, note), at);
            }
            if (gen() % 200 == 0) set (*p, id ((int) (gen() % 2), "Function"), (float) (gen() % 4));
            if (gen() % 100 == 0) set (*p, id ((int) (gen() % 2), "Button"), (float) (gen() % 2));
            if (gen() % 500 == 0) p->processBlockBypassed (buffer, midi);
            else                  p->processBlock (buffer, midi);
            worst = juce::jmax (worst, buffer.getMagnitude (0, 128));
        }
        const auto after = play (*p, 48000 * 12);
        CHECK (worst <= 1.1f && peak (after.l, 48000 * 11) < 0.001f && peak (after.r, 48000 * 11) < 0.001f,
               "stuck-note test: loudest %.2f, silent at the end (%.6f)", worst, peak (after.l, 48000 * 11));
    }
}

// ------------------------------------------------------------------------------------------------ 5: Mod

// Logic's transport, as far as the plugin asks about it.
struct Transport : juce::AudioPlayHead
{
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setIsPlaying (playing); return p; }
};

struct Midi { juce::MidiMessage message; long long at; };

static std::unique_ptr<ModProcessor> makeMod (double rate = 48000.0)
{
    auto p = std::make_unique<ModProcessor>();
    p->setPlayConfigDetails (0, 0, rate, 256);
    p->prepareToPlay (rate, 256);
    return p;
}

// Runs Mod for n samples, with notes at given samples; returns everything that came out.
static std::vector<Midi> run (ModProcessor& p, int n, const std::vector<Note>& notes = {})
{
    std::vector<Midi> out;
    juce::AudioBuffer<float> buffer (0, 256);
    size_t next = 0;
    for (int pos = 0; pos < n; pos += 256)
    {
        const int len = juce::jmin (256, n - pos);
        buffer.setSize (0, len, false, false, true);
        juce::MidiBuffer midi;
        for (; next < notes.size() && notes[next].at < pos + len; ++next)
        {
            const auto& e = notes[next];
            midi.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.velocity)
                                : juce::MidiMessage::noteOff (1, e.note), e.at - pos);
        }
        p.processBlock (buffer, midi);
        for (const auto meta : midi) out.push_back ({ meta.getMessage(), pos + meta.samplePosition });
    }
    return out;
}

static int lastValue (const std::vector<Midi>& m, int coarse, int fine, int otherwise = -1)
{
    int high = 0, value = otherwise;
    for (const auto& e : m)
    {
        if (e.message.isControllerOfType (coarse)) high = e.message.getControllerValue();
        if (e.message.isControllerOfType (fine))   value = high * 128 + e.message.getControllerValue();
    }
    return value;
}

// which notes and pulse switches are still on
struct Sounding
{
    std::array<std::array<int, 128>, 16> notes {};
    int pulse[2] = { 0, 0 };
    void feed (const juce::MidiMessage& m)
    {
        if (m.isNoteOn())  ++notes[(size_t) m.getChannel() - 1][(size_t) m.getNoteNumber()];
        if (m.isNoteOff()) notes[(size_t) m.getChannel() - 1][(size_t) m.getNoteNumber()] = 0;
        if (m.isControllerOfType (85)) pulse[0] = m.getControllerValue();
        if (m.isControllerOfType (86)) pulse[1] = m.getControllerValue();
    }
    void feed (const std::vector<Midi>& v) { for (const auto& e : v) feed (e.message); }
    int count() const { int n = 0; for (const auto& c : notes) for (int x : c) n += x; return n + (pulse[0] > 0) + (pulse[1] > 0); }
};

static void testMod()
{
    {
        auto p = makeMod();
        CHECK (p->isMidiEffect() && p->getTotalNumOutputChannels() == 0 && p->getTotalNumInputChannels() == 0, "Mod is a MIDI effect without audio");
        const auto out = run (*p, 48000);
        bool only = ! out.empty();
        int top = 0;
        for (const auto& e : out)
            only = only && e.message.isController() && e.message.getChannel() == 7;
        for (const auto& e : out) if (e.message.isControllerOfType (14)) top = juce::jmax (top, e.message.getControllerValue());
        CHECK (only && top == 127 && lastValue (out, 15, 47) == 0, "first load: the LFO sweeps CC 14+46 on channel 7, the envelope rests on 15+47");
    }
    {   // pass-through: notes (their sound still plays) and controllers
        auto p = makeMod();
        juce::AudioBuffer<float> buffer (0, 256);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (3, 60, (juce::uint8) 99), 5);
        midi.addEvent (juce::MidiMessage::noteOff (3, 60), 200);
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, 64), 201);
        midi.addEvent (juce::MidiMessage::pitchWheel (1, 9000), 202);
        p->processBlock (buffer, midi);
        int found = 0;
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            if (m.isNoteOn()  && meta.samplePosition == 5   && m.getNoteNumber() == 60 && m.getChannel() == 3 && m.getVelocity() == 99) ++found;
            if (m.isNoteOff() && meta.samplePosition == 200 && m.getNoteNumber() == 60) ++found;
            if (m.isControllerOfType (1) && meta.samplePosition == 201) ++found;
            if (m.isPitchWheel() && meta.samplePosition == 202) ++found;
        }
        CHECK (found == 4, "notes, controllers and pitch bend pass through at their own moment (%d of 4)", found);
    }
    {   // a note plays the envelope
        auto p = makeMod();
        run (*p, 4800);
        const auto held = run (*p, 48000, { { 100, 60, 100, true } });
        CHECK (std::abs (lastValue (held, 15, 47) - 8192) < 60, "a held note: the envelope settles at Sustain (%d)", lastValue (held, 15, 47));
        const auto released = run (*p, 96000, { { 0, 60, 0, false } });
        CHECK (lastValue (released, 15, 47) == 0, "released: back to 0");
    }
    {   // the button, and All Notes Off
        auto p = makeMod();
        std::unique_ptr<juce::AudioProcessorEditor> e (p->createEditorAndMakeActive());
        auto* editor = dynamic_cast<UpkEditor*> (e.get());
        auto& button = editor->getPanel().button (1);
        button.press();
        const auto held = run (*p, 48000);
        editor->getPanel().tickNow();
        CHECK (lastValue (held, 15, 47) > 7000 && button.isLit(), "holding the button holds the envelope, and the lamp is lit");
        button.release();
        CHECK (lastValue (run (*p, 96000), 15, 47) == 0, "letting go releases it");
        button.press(); run (*p, 4800);
        p->editorBeingDeleted (e.get());
        e.reset();
        CHECK (p->value (id (1, "Button")) < 0.5f && lastValue (run (*p, 96000), 15, 47) == 0, "closing the window while it is held lets go");

        run (*p, 48000, { { 0, 60, 100, true } });
        juce::AudioBuffer<float> buffer (0, 256);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        p->processBlock (buffer, midi);
        CHECK (lastValue (run (*p, 96000), 15, 47) == 0, "All Notes Off releases the envelope");
    }
    {   // a project saved with a button down plays nothing on loading
        auto p = makeMod();
        set (*p, id (1, "Button"), 1.0f);
        juce::MemoryBlock block;
        p->getStateInformation (block);
        auto q = makeMod();
        q->setStateInformation (block.getData(), (int) block.getSize());
        const auto out = run (*q, 24000);
        CHECK (lastValue (out, 15, 47) == 0, "loading a project saved with a button down plays nothing");
    }
    {   // the sequencer sends its own notes in place of the ones that clock it; Stop ends them; Play starts at step 1
        auto p = makeMod();
        Transport transport;
        p->setPlayHead (&transport);
        set (*p, id (0, "Function"), 5);
        set (*p, id (0, "SendAs"), 1);
        set (*p, id (1, "Note"), 100);
        const float knob[4] = { 50.0f, 60.0f, 70.0f, 80.0f };
        for (int k = 0; k < 4; ++k) set (*p, knobId (0, k), knob[k]);
        auto clock = [&] { return run (*p, 9600, { { 10, 36, 100, true }, { 4800, 36, 0, false } }); };
        auto first = [] (const std::vector<Midi>& m) { for (const auto& e : m) if (e.message.isNoteOn()) return e.message.getNoteNumber(); return -1; };
        auto expected = [&] (int step) { return upk::ModEngine::sequencerNote (knob[step] * 0.01f, 0, 0, 0); };
        transport.playing = true;
        const auto one = clock();
        bool passed = false;
        for (const auto& e : one) passed = passed || (e.message.isNoteOnOrOff() && e.message.getNoteNumber() == 36);
        CHECK (first (one) == expected (0) && ! passed, "sequencer: a note in, step 1's note out (%d), the clocking note is used up", first (one));
        CHECK (first (clock()) == expected (1) && first (clock()) == expected (2), "then steps 2 and 3");
        Sounding s;
        s.feed (run (*p, 4800, { { 10, 36, 100, true } }));
        transport.playing = false;
        s.feed (run (*p, 4800));
        CHECK (s.count() == 0, "Stop ends the sounding note");
        run (*p, 256, { { 0, 36, 0, false } });
        transport.playing = true;
        CHECK (first (clock()) == expected (0), "Play again: step 1");
        p->setPlayHead (nullptr);
    }
    {   // bypass: what is on goes off, notes pass through
        auto p = makeMod();
        set (*p, id (0, "Function"), 6);        // pulse shaper, long pulse
        set (*p, id (0, "SendAs"), 2);
        set (*p, knobId (0, 0), 0);
        set (*p, knobId (0, 1), 90);
        set (*p, knobId (0, 3), 0);
        Sounding s;
        s.feed (run (*p, 2400, { { 10, 60, 100, true } }));
        const int before = s.count();
        juce::AudioBuffer<float> buffer (0, 256);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 100), 3);
        p->processBlockBypassed (buffer, midi);
        bool passed = false;
        for (const auto meta : midi) { s.feed (meta.getMessage()); passed = passed || (meta.getMessage().isNoteOn() && meta.getMessage().getNoteNumber() == 72); }
        s.notes[0][72] = 0;
        CHECK (before >= 2 && s.count() == 0 && passed, "bypass ends the pulse and its note (%d were on) and passes your notes", before);
    }
    {   // reset (Logic does this between plays)
        auto p = makeMod();
        set (*p, id (0, "Function"), 5);
        set (*p, id (0, "SendAs"), 1);
        Sounding s;
        s.feed (run (*p, 4800, { { 10, 36, 100, true } }));
        const int before = s.count();
        p->reset();
        s.feed (run (*p, 4800));
        CHECK (before == 1 && s.count() == 0, "after a reset no note is left on");
    }
    {   // the MIDI channel setting
        auto p = makeMod();
        set (*p, "midiChannel", 3);
        bool only = true;
        for (const auto& e : run (*p, 9600)) only = only && e.message.getChannel() == 3;
        CHECK (only, "MIDI channel 3: everything goes out on 3");
    }
}

// ------------------------------------------------------------------------------------------------ 6: automation

static void testAutomation()
{
    std::mt19937 gen (77);
    for (double rate : { 44100.0, 96000.0 })
    {
        auto p = makeDrums (rate);
        juce::AudioBuffer<float> buffer (2, 64);
        float worst = 0.0f;
        bool finite = true;
        for (int b = 0; b < 4000; ++b)
        {
            for (auto* prm : p->getParameters())
                if (gen() % 8 == 0) prm->setValueNotifyingHost ((float) (gen() % 1001) / 1000.0f);
            juce::MidiBuffer midi;
            if (gen() % 4 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, p->value (id (0, "Note")) > 0 ? (int) p->value (id (0, "Note")) : 36,
                                                                          (juce::uint8) 100), (int) (gen() % 64));
            p->processBlock (buffer, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 64; ++i)
                {
                    const float v = buffer.getSample (c, i);
                    finite = finite && std::isfinite (v);
                    worst = juce::jmax (worst, std::fabs (v));
                }
        }
        CHECK (finite && worst <= 1.1f, "%.0f Hz: every control automated at once: loudest %.2f", rate, worst);
    }
    for (double rate : { 44100.0, 96000.0 })
    {
        auto p = makeMod (rate);
        juce::AudioBuffer<float> buffer (0, 64);
        Sounding s;
        bool fine = true;
        int sent = 0;
        for (int b = 0; b < 6000; ++b)
        {
            for (auto* prm : p->getParameters())
                if (gen() % 40 == 0) prm->setValueNotifyingHost ((float) (gen() % 1001) / 1000.0f);
            juce::MidiBuffer midi;
            const int note = 36 + (int) (gen() % 3);
            if (gen() % 4 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), (int) (gen() % 64));
            if (gen() % 3 == 0) midi.addEvent (juce::MidiMessage::noteOff (1, note), 63);
            if (gen() % 300 == 0) p->processBlockBypassed (buffer, midi);
            else                  p->processBlock (buffer, midi);
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();
                fine = fine && meta.samplePosition >= 0 && meta.samplePosition < 64;
                if (m.getNoteNumber() < 36 || m.getNoteNumber() > 38 || ! m.isNoteOnOrOff()) ++sent;
            }
        }
        // end: bypass switches everything off; follow the plugin's own notes and pulses from a clean start
        auto q = makeMod (rate);
        set (*q, id (0, "Function"), 7);
        set (*q, id (1, "Function"), 5);
        set (*q, id (0, "SendAs"), 2);
        set (*q, id (1, "SendAs"), 2);
        set (*q, "midiChannel", 9);
        for (int b = 0; b < 6000; ++b)
        {
            if (gen() % 50 == 0) set (*q, knobId ((int) (gen() % 2), (int) (gen() % 4)), (float) (gen() % 101));
            if (gen() % 400 == 0) set (*q, id (0, "Function"), (float) (5 + gen() % 3));
            if (gen() % 400 == 0) set (*q, id (0, "SendAs"), (float) (gen() % 3));
            if (gen() % 600 == 0) set (*q, "midiChannel", (float) (8 + gen() % 3));
            juce::MidiBuffer midi;
            if (gen() % 20 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 3);
            if (gen() % 20 == 0) midi.addEvent (juce::MidiMessage::noteOff (1, 36), 40);
            q->processBlock (buffer, midi);
            for (const auto meta : midi)
                if (meta.getMessage().getChannel() != 1) s.feed (meta.getMessage());
        }
        juce::MidiBuffer midi;
        q->processBlockBypassed (buffer, midi);
        for (const auto meta : midi) s.feed (meta.getMessage());
        CHECK (fine && sent > 100 && s.count() == 0, "%.0f Hz: Mod with everything changing: %d messages, nothing left on (%d)", rate, sent, s.count());
    }
}

// ------------------------------------------------------------------------------------------------ 7: the panels

static std::vector<UpkTextBox> collectTexts (UpkEditor& editor)
{
    auto& panel = editor.getPanel();
    std::vector<UpkTextBox> texts;
    auto& backdrop = panel.getBackdrop();
    backdrop.setBufferedToImage (false);
    upkTextLog() = &texts;
    editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f);
    upkTextLog() = nullptr;
    backdrop.setBufferedToImage (true);
    for (auto* child : panel.getChildren())
        if (auto* tag = dynamic_cast<UpTag*> (child))
            if (tag->isVisible() && tag->getText().isNotEmpty())
            {
                const float h = tag->getSize() * 0.96f;
                const float w = UpStyle::widthOf (tag->getText(), tag->getFont());
                texts.push_back ({ { (float) tag->getX() + ((float) tag->getWidth() - w) * 0.5f, (float) tag->getY() + tag->getSize() * 0.16f, w, h }, tag->getText() });
                if (w > (float) tag->getWidth()) texts.push_back ({ { -10.0f, 0.0f, 1.0f, 1.0f }, "TOO WIDE: " + tag->getText() });
            }
    return texts;
}

static void checkLayout (UpkProcessor& proc, UpkEditor& editor, const char* what)
{
    auto& panel = editor.getPanel();
    panel.tickNow();
    const auto texts = collectTexts (editor);
    const juce::Rectangle<float> whole (0.0f, 0.0f, (float) UpStyle::panelW, (float) UpStyle::panelH);
    int bad = 0;
    for (size_t i = 0; i < texts.size(); ++i)
    {
        if (! whole.reduced (4.0f).contains (texts[i].box)) { ++bad; std::printf ("  leaves the panel: %s\n", texts[i].text.toRawUTF8()); }
        for (size_t j = i + 1; j < texts.size(); ++j)
            if (texts[i].box.intersects (texts[j].box)) { ++bad; std::printf ("  texts touch: %s / %s\n", texts[i].text.toRawUTF8(), texts[j].text.toRawUTF8()); }
    }
    std::vector<std::pair<juce::String, juce::Rectangle<float>>> controls;
    for (const auto& [name, c] : panel.controls())
        if (c->isVisible())
            controls.push_back ({ name, c->getBounds().toFloat() });
    for (auto* child : panel.getChildren())
    {
        if (dynamic_cast<UpScope*> (child) != nullptr) controls.push_back ({ "scope", child->getBounds().toFloat() });
        if (child->getName() == "zoom") controls.push_back ({ "zoom", child->getBounds().toFloat() });
    }
    for (size_t i = 0; i < controls.size(); ++i)
    {
        if (! whole.contains (controls[i].second)) { ++bad; std::printf ("  control leaves the panel: %s\n", controls[i].first.toRawUTF8()); }
        for (size_t j = i + 1; j < controls.size(); ++j)
            if (controls[i].second.intersects (controls[j].second)) { ++bad; std::printf ("  controls overlap: %s / %s\n", controls[i].first.toRawUTF8(), controls[j].first.toRawUTF8()); }
        if (controls[i].first == "outputMode") continue;       // its own texts are inside it
        for (const auto& t : texts)
            if (controls[i].second.intersects (t.box)) { ++bad; std::printf ("  text on a control: %s on %s\n", t.text.toRawUTF8(), controls[i].first.toRawUTF8()); }
    }
    // the two lamps' labels stay inside the section's frame
    for (const auto& t : texts)
        if (t.box.getCentreY() > 484.0f && t.box.getCentreY() < 528.0f && t.box.getRight() > 448.0f) { ++bad; std::printf ("  past the frame: %s\n", t.text.toRawUTF8()); }
    // every menu shows its choice
    for (auto* child : panel.getChildren())
        if (auto* box = dynamic_cast<juce::ComboBox*> (child))
            if (box->isVisible() && (box->getText().isEmpty() || box->getSelectedId() == 0))
            { ++bad; std::printf ("  menu shows nothing: %s\n", box->getName().toRawUTF8()); }
    // every entry of every menu fits the closed menu
    for (auto* child : panel.getChildren())
        if (auto* box = dynamic_cast<juce::ComboBox*> (child))
            for (int i = 0; box->isVisible() && i < box->getNumItems(); ++i)
                if (UpStyle::widthOf (box->getItemText (i), UpStyle::menuFont()) > UpLookAndFeel::menuTextRoom (*box))
                { ++bad; std::printf ("  menu entry too wide: %s\n", box->getItemText (i).toRawUTF8()); }
    juce::ignoreUnused (proc);
    CHECK (bad == 0 && texts.size() > 20, "%s: %d texts and %d controls, %d collisions", what, (int) texts.size(), (int) controls.size(), bad);
}

static void testTitle (UpkProcessor& proc, const char* what)
{
    using namespace UpStyle;
    CHECK (titleWidth() > 100.0f && titleWidth() <= titleRight - titleLeft, "%s: title width %.0f of %.0f", what, titleWidth(), titleRight - titleLeft);
    for (float s : { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f })
    {
        std::unique_ptr<juce::AudioProcessorEditor> e (proc.createEditorAndMakeActive());
        auto* editor = dynamic_cast<UpkEditor*> (e.get());
        for (int z = 0; z < UpkProcessor::kNumZooms; ++z)
            if (UpkProcessor::kZooms[z] == s) editor->setZoom (z);
        const auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * s); y < (int) (35 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (e->getWidth() == juce::roundToInt (panelW * s) && e->getHeight() == juce::roundToInt (panelH * s)
               && inside > 60 && spill == 0, "%s at %.0f%%: window %dx%d, title inside its ornaments (%d pixels in, %d out)",
               what, s * 100.0f, e->getWidth(), e->getHeight(), inside, spill);
        proc.editorBeingDeleted (e.get());
    }
    proc.setZoom (1);
}

static void testDrawingCost (UpkProcessor& proc, const char* what)
{
    for (int zoom : { 1, 5 })
    {
        proc.setZoom (zoom);
        std::unique_ptr<juce::AudioProcessorEditor> e (proc.createEditorAndMakeActive());
        auto* editor = dynamic_cast<UpkEditor*> (e.get());
        const float s = UpkProcessor::kZooms[zoom];
        juce::Image img (juce::Image::ARGB, e->getWidth(), e->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : editor->getPanel().liveAreas())
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                e->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = editor->getPanel().getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        CHECK (backdrop.getCachedComponentImage() != nullptr, "%s: the fixed artwork is a stored picture", what);
        CHECK (tick < 0.6 * whole && tick < 6.0, "%s at %.0f%%: live update %.2f ms, whole panel %.2f ms (limit 6 ms)", what, s * 100.0f, tick, whole);
        proc.editorBeingDeleted (e.get());
    }
    proc.setZoom (1);
}

// The gold lines (title ornaments and the flow of the signal) are really drawn: gold pixels where they must be.
static void testLines (UpkProcessor& proc, const char* what)
{
    std::unique_ptr<juce::AudioProcessorEditor> e (proc.createEditorAndMakeActive());
    const auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
    const juce::Point<int> on[] = { { 100, 25 }, { 580, 25 },                    // title ornaments
                                    { 120, 170 }, { 475, 170 }, { 120, 374 }, { 475, 374 },     // button to knobs to output
                                    { 664, 300 }, { 652, 430 }, { 550, 506 }, { 550, 494 } };   // output to the section below
    int missing = 0;
    for (auto p : on)
    {
        bool found = false;
        for (int dx = -2; dx <= 2; ++dx)
            for (int dy = -2; dy <= 2; ++dy)
            {
                const auto c = img.getPixelAt (p.x * 2 + dx, p.y * 2 + dy);
                if (c.getRed() > 45 && c.getRed() > c.getGreen() && c.getGreen() > c.getBlue() + 8) found = true;
            }
        if (! found) { ++missing; std::printf ("  no gold line at %d, %d\n", p.x, p.y); }
    }
    CHECK (missing == 0, "%s: the gold lines are drawn (%d of 10 missing)", what, missing);
    proc.editorBeingDeleted (e.get());
}

// A new hit always redraws the output picture, even when it is as long as the one before.
static void testScopeRefresh()
{
    auto p = makeDrums();
    std::unique_ptr<juce::AudioProcessorEditor> e (p->createEditorAndMakeActive());
    auto& panel = dynamic_cast<UpkEditor*> (e.get())->getPanel();
    play (*p, 12000, { { 0, 36, 127, true } });
    panel.tickNow();
    const auto bass = panel.scope (0).getPoints();
    set (*p, id (0, "Function"), 3);
    play (*p, 48000);
    play (*p, 12000, { { 0, 36, 127, true } });
    panel.tickNow();
    CHECK (panel.scope (0).getPoints() != bass, "the output picture follows each new hit");
    p->editorBeingDeleted (e.get());
}

// A new function starts a new output picture, however long the old one had run.
static void testModScope()
{
    auto p = makeMod();
    std::unique_ptr<juce::AudioProcessorEditor> e (p->createEditorAndMakeActive());
    auto& panel = dynamic_cast<UpkEditor*> (e.get())->getPanel();
    set (*p, id (1, "Function"), 4);
    set (*p, knobId (1, 2), 100);                       // the ball thrown from the top
    run (*p, 96000, { { 0, 60, 100, true } });
    panel.tickNow();
    const auto ball = panel.scope (1).getPoints();
    const int ballCount = panel.scope (1).getCount();
    set (*p, id (1, "Function"), 1);
    run (*p, 96000);                                    // as long as before, and nothing plays the envelope
    panel.tickNow();
    float highest = -1.0f;
    for (int i = 0; i < panel.scope (1).getCount(); ++i) highest = juce::jmax (highest, panel.scope (1).getPoints()[(size_t) i]);
    float played = -1.0f;
    for (int i = 0; i < ballCount; ++i) played = juce::jmax (played, ball[(size_t) i]);
    CHECK (ballCount > 20 && played > -0.9f && highest <= -0.99f, "Mod: a new function starts a new picture (before %.2f, after %.2f)", played, highest);
    p->editorBeingDeleted (e.get());
}

static void testPanels()
{
    auto drums = makeDrums();
    ModProcessor mod;
    testLines (*drums, "Drums");
    testLines (mod, "Mod");
    testScopeRefresh();
    testModScope();
    testTitle (*drums, "Drums");
    testTitle (mod, "Mod");
    {
        std::unique_ptr<juce::AudioProcessorEditor> e (drums->createEditorAndMakeActive());
        auto* editor = dynamic_cast<UpkEditor*> (e.get());
        auto& panel = editor->getPanel();
        for (int f = 0; f < 4; ++f)
        {
            set (*drums, id (0, "Function"), (float) f);
            set (*drums, id (1, "Function"), (float) ((f + 2) % 4));
            for (float v : { 0.0f, 50.0f, 100.0f })
            {
                for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) set (*drums, knobId (c, k), v);
                checkLayout (*drums, *editor, ("Drums, function " + juce::String (f) + ", knobs " + juce::String (v)).toRawUTF8());
            }
        }
        set (*drums, id (0, "Function"), 2);
        panel.tickNow();
        CHECK (UpStyle::dimOf (*panel.findControl (knobId (0, 0))) < 0.99f && panel.knobValue (0, 0).isEmpty(), "hi-hat: its knobs are dimmed (it has none)");
        set (*drums, id (0, "Function"), 3);
        set (*drums, knobId (0, 3), 50);
        panel.tickNow();
        CHECK (UpStyle::dimOf (*panel.findControl (knobId (0, 0))) > 0.99f && panel.knobName (0, 1) == "FM amount"
               && panel.knobValue (0, 3) == "Clean", "FM drum: knobs named and lit");
        drums->editorBeingDeleted (e.get());
    }
    {
        std::unique_ptr<juce::AudioProcessorEditor> e (mod.createEditorAndMakeActive());
        auto* editor = dynamic_cast<UpkEditor*> (e.get());
        auto& panel = editor->getPanel();
        auto shown = [&] (const juce::String& paramId) { return panel.findControl (paramId)->isVisible(); };
        for (int f = 0; f < 8; ++f)
            for (int sendAs = 0; sendAs < 3; ++sendAs)
                for (float v : { 0.0f, 50.0f, 100.0f })
                {
                    set (mod, id (0, "Function"), (float) f);
                    set (mod, id (1, "Function"), (float) ((f + 4) % 8));
                    for (int c = 0; c < 2; ++c)
                    {
                        set (mod, id (c, "SendAs"), (float) sendAs);
                        for (int k = 0; k < 4; ++k) set (mod, knobId (c, k), v);
                    }
                    checkLayout (mod, *editor, ("Mod, function " + juce::String (f) + ", send " + juce::String (sendAs) + ", knobs " + juce::String (v)).toRawUTF8());
                }
        // the longest texts: sharps, long names
        set (mod, id (0, "Function"), 5); set (mod, id (1, "Function"), 5);
        for (int c = 0; c < 2; ++c)
        {
            set (mod, id (c, "SendAs"), 2); set (mod, id (c, "Scale"), 13); set (mod, id (c, "Key"), 10); set (mod, id (c, "Snap"), 1);
            set (mod, id (c, "ResetNote"), 123); set (mod, id (c, "Note"), 123);
        }
        checkLayout (mod, *editor, "Mod, sequencer with the longest names");
        auto menuText = [&] (const juce::String& paramId) { return dynamic_cast<juce::ComboBox*> (panel.findControl (paramId))->getText(); };
        CHECK (menuText (id (0, "SendAs")) == "Send both" && menuText (id (0, "Snap")) == "Semitones" && menuText (id (0, "Key")) == "Key A#"
               && menuText (id (0, "ResetNote")).startsWith ("Reset: "), "menus: %s, %s, %s, %s", menuText (id (0, "SendAs")).toRawUTF8(),
               menuText (id (0, "Snap")).toRawUTF8(), menuText (id (0, "Key")).toRawUTF8(), menuText (id (0, "ResetNote")).toRawUTF8());
        panel.tickNow();
        CHECK (shown (id (0, "SendAs")) && shown (id (0, "ResetNote")) && shown (id (0, "Scale")) && ! shown (id (0, "OutNote")),
               "sequencer: Send as, Reset note and the scale controls appear");
        set (mod, id (0, "SendAs"), 0); panel.tickNow();
        CHECK (shown (id (0, "SendAs")) && ! shown (id (0, "Scale")) && ! shown (id (0, "Key")), "sequencer sending CC only: no scale controls");
        set (mod, id (0, "Function"), 6); set (mod, id (0, "SendAs"), 1); panel.tickNow();
        CHECK (shown (id (0, "SendAs")) && shown (id (0, "OutNote")) && ! shown (id (0, "ResetNote")) && ! shown (id (0, "Scale")),
               "pulse shaper sending notes: the output note appears");
        set (mod, id (0, "Function"), 2); panel.tickNow();
        CHECK (! shown (id (0, "SendAs")) && ! shown (id (0, "OutNote")) && ! shown (id (0, "ResetNote")) && ! shown (id (0, "Scale")),
               "LFO: none of them");
        set (mod, id (0, "Function"), 1); panel.tickNow();
        CHECK (panel.knobName (0, 0) == "Attack" && UpStyle::dimOf (*panel.findControl (knobId (0, 2))) < 0.99f
               && panel.knobValue (0, 2).isEmpty() && UpStyle::dimOf (*panel.findControl (knobId (0, 0))) > 0.99f,
               "AD: two knobs, the other two dimmed");
        set (mod, id (0, "Function"), 2);
        set (mod, knobId (0, 0), 55); set (mod, knobId (0, 1), 10); set (mod, knobId (0, 2), 50); set (mod, knobId (0, 3), 50);
        panel.tickNow();
        CHECK (panel.knobValue (0, 1) == "Sine" && panel.knobValue (0, 2) == "0" && panel.knobValue (0, 0).endsWith (" Hz"),
               "LFO values: %s, %s, %s", panel.knobValue (0, 0).toRawUTF8(), panel.knobValue (0, 1).toRawUTF8(), panel.knobValue (0, 2).toRawUTF8());
        mod.editorBeingDeleted (e.get());
    }
    testDrawingCost (*drums, "Drums");
    testDrawingCost (mod, "Mod");
}

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (const char* name, UpkProcessor& proc, int zoom, std::function<void()> then = {})
    {
        proc.setZoom (zoom);
        std::unique_ptr<juce::AudioProcessorEditor> e (proc.createEditorAndMakeActive());
        if (then) then();
        dynamic_cast<UpkEditor*> (e.get())->getPanel().tickNow();
        const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, zoom == 1 ? 2.0f : 1.0f);
        juce::FileOutputStream os (dir.getChildFile (name));
        os.setPosition (0); os.truncate();
        juce::PNGImageFormat().writeImageToStream (image, os);
        proc.editorBeingDeleted (e.get());
        std::printf ("wrote %s\n", name);
    };
    {
        auto d = makeDrums();
        shoot ("panel-1-drums-after-hits.png", *d, 1, [&] { play (*d, 12000, { { 0, 36, 110, true }, { 0, 38, 110, true } }); });
        set (*d, id (0, "Function"), 2);
        set (*d, id (1, "Function"), 3);
        set (*d, "outputMode", 1);
        shoot ("panel-2-drums-hihat-fm-split.png", *d, 1, [&] { play (*d, 12000, { { 0, 36, 110, true }, { 0, 38, 110, true } }); });
        shoot ("panel-3-drums-75.png", *d, 0);
        shoot ("panel-4-drums-200.png", *d, 5);
    }
    {
        auto m = makeMod();
        auto after = [&] (std::initializer_list<Note> notes, int samples)
        {
            return [&m, notes = std::vector<Note> (notes), samples]
            {
                run (*m, samples, notes);
            };
        };
        shoot ("panel-5-mod-first-load.png", *m, 1, after ({ { 24000, 60, 100, true }, { 96000, 60, 0, false } }, 150000));
        set (*m, id (0, "Function"), 5);
        set (*m, id (0, "SendAs"), 2);
        set (*m, id (0, "Scale"), 13);
        set (*m, id (1, "Function"), 6);
        set (*m, id (1, "SendAs"), 1);
        const float seq[4] = { 50.0f, 62.0f, 70.0f, 88.0f };
        for (int k = 0; k < 4; ++k) set (*m, knobId (0, k), seq[k]);
        shoot ("panel-6-mod-sequencer-shaper.png", *m, 1, after ({ { 100, 60, 100, true }, { 9000, 60, 0, false }, { 30000, 62, 100, true },
                                                                    { 40000, 62, 0, false }, { 60000, 64, 100, true } }, 100000));
        set (*m, id (0, "Function"), 4);
        set (*m, id (1, "Function"), 7);
        set (*m, id (1, "SendAs"), 2);
        shoot ("panel-7-mod-ball-randomizer.png", *m, 1, after ({ { 100, 60, 100, true }, { 4000, 60, 0, false } }, 90000));
        set (*m, id (0, "Function"), 1);
        set (*m, id (1, "Function"), 3);
        shoot ("panel-8-mod-ad-tap.png", *m, 1, after ({ { 100, 60, 100, true }, { 4000, 60, 0, false }, { 30000, 60, 100, true } }, 90000));
        shoot ("panel-9-mod-75.png", *m, 0);
        shoot ("panel-10-mod-200.png", *m, 5);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    bool write = false;
    const juce::File dir (UPK_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") write = true;
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File (argv[i + 1])); return 0; }
    }
    if (write) dir.createDirectory();
    {
        DrumsProcessor d;
        ModProcessor m;
        testControlList (d, dir, "drums", 19, write);
        testControlList (m, dir, "mod", 27, write);
    }
    testOldProjects (dir, "drums", [] { return std::unique_ptr<UpkProcessor> (new DrumsProcessor()); }, write);
    testOldProjects (dir, "mod", [] { return std::unique_ptr<UpkProcessor> (new ModProcessor()); }, write);
    testNotes();
    testButtonsAndStops();
    testMod();
    testAutomation();
    testPanels();
    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
