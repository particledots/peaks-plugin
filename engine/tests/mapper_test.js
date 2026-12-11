// Runs the real Unofficial Peaks Mapper with a stand-in for Logic's Scripter, fed by the engine's real MIDI stream
// (from upk_ccdump). Also chains it with copies of the Tetrad and Hillside mappers (tests/fixtures), in both orders,
// to show that the plugins can share a track.
// Usage: UPK_CCDUMP=<path to upk_ccdump> node mapper_test.js <Peaks-Mapper.js> <Tetrad-Mapper.js> <Hillside-Mapper.js>

"use strict";
const fs = require("fs");
const vm = require("vm");
const { execFileSync } = require("child_process");

let checks = 0, failures = 0;
function expect(ok, what) { checks++; if (!ok) { failures++; console.log("FAIL: " + what); } }

const [mapperText, tetradText, hillsideText] = [2, 3, 4].map(i => fs.readFileSync(process.argv[i], "utf8"));

function readDump(scene) {
    const lines = execFileSync(process.env.UPK_CCDUMP, [scene], { maxBuffer: 1 << 28 }).toString().trim().split("\n");
    return lines.map(line => {
        const p = line.split(" ");
        return p[0] === "note" ? { note: true, sample: +p[1], channel: +p[2], pitch: +p[3], velocity: +p[4] }
                               : { sample: +p[0], channel: +p[1], cc: +p[2], value: +p[3] };
    });
}

function makeScripter(text, settings, callParameterChanged, passTo) {
    const out = { passed: [], targets: [] };
    class Event { send() { out.passed.push(this); if (passTo) passTo(this); } trace() {} }
    class ControlChange extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, number: 0, value: 0 }, o); } }
    class NoteOn extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, pitch: 60, velocity: 100 }, o); } }
    class NoteOff extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, pitch: 60, velocity: 0 }, o); } }
    class TargetEvent { constructor() { this.target = ""; this.value = 0; } send() { out.targets.push({ target: this.target, value: this.value }); } }
    const values = {};
    const sandbox = {
        Event, ControlChange, NoteOn, NoteOff, TargetEvent, Math,
        GetParameter: (name) => { if (!(name in values)) throw new Error("GetParameter unknown name " + name); return values[name]; },
        Trace: () => {},
    };
    vm.createContext(sandbox);
    vm.runInContext(text, sandbox);
    const params = vm.runInContext("PluginParameters", sandbox);
    params.forEach(p => { if (p.type !== "target") values[p.name] = p.defaultValue !== undefined ? p.defaultValue : 0; });
    for (const [name, v] of Object.entries(settings)) {
        if (!(name in values)) throw new Error("test uses unknown setting " + name);
        values[name] = v;
        if (callParameterChanged) sandbox.ParameterChanged(params.findIndex(p => p.name === name), v);
    }
    return { sandbox, params, out };
}
const lane = (s, n) => s.out.targets.filter(t => t.target === "Lane " + n + " target").map(t => t.value);
const feed = (s, events) => {
    for (const e of events) {
        const { ControlChange, NoteOn, NoteOff } = s.sandbox;
        s.sandbox.HandleMIDI(e.note ? new (e.velocity > 0 ? NoteOn : NoteOff)({ channel: e.channel, pitch: e.pitch, velocity: e.velocity })
                                    : new ControlChange({ channel: e.channel, number: e.cc, value: e.value }));
    }
};

const values = readDump("values"), pulses = readDump("pulses");
expect(values.length > 2000 && values.every(e => !e.note && e.channel === 7 && [14, 46, 15, 47].includes(e.cc)),
    "values scene: CC 14, 46, 15, 47 on channel 7 only (" + values.length + " messages)");
expect(pulses.some(e => e.note) && pulses.every(e => e.channel === 7 && (e.note || [15, 47, 85].includes(e.cc))),
    "pulses scene: notes and CC 15, 47, 85 on channel 7 only");

// what the engine meant at each fine message
function decode(events, coarseCc, fineCc) {
    let coarse = 0;
    const out = [];
    for (const e of events) {
        if (e.cc === coarseCc) coarse = e.value;
        if (e.cc === fineCc) out.push((coarse * 128 + e.value) / 16383);
    }
    return out;
}

// 1. the script itself
{
    const { params } = makeScripter(mapperText, {}, false);
    const names = params.map(p => p.name);
    expect(params.length === 33 && new Set(names).size === 33, "33 settings with unique names");
    expect(params.filter(p => p.type === "target").length === 8, "8 Learn targets");
    expect(params[0].name === "Peaks MIDI channel" && params[0].defaultValue === 7, "channel setting, 7 by default");
    expect(params.find(p => p.name === "Lane 1 source").valueStrings.join() === "Off,Channel 1,Channel 2", "Source menu in its fixed order");
    expect(/^[\x09\x0a\x0d -~]*$/.test(mapperText), "plain characters only (safe to paste)");
}
// 2. nothing set up: our CC stops, everything else passes
{
    const s = makeScripter(mapperText, {}, false);
    feed(s, values);
    expect(s.out.passed.length === 0 && s.out.targets.length === 0, "the whole CC stream stops at the mapper, no knob moves");
    const p = makeScripter(mapperText, {}, false);
    feed(p, pulses);
    expect(p.out.passed.length === pulses.filter(e => e.note).length && p.out.passed.every(e => e.pitch !== undefined), "the plugin's notes pass through");
    const o = makeScripter(mapperText, {}, false);
    feed(o, [{ channel: 12, cc: 14, value: 1 }, { channel: 16, cc: 46, value: 2 }, { channel: 7, cc: 1, value: 3 }, { note: true, channel: 1, pitch: 60, velocity: 90 }]);
    expect(o.out.passed.length === 4, "other channels, other CC and your notes pass through");
}
// 3. lanes follow the two channels, whether set before or after the script starts
for (const changed of [false, true]) {
    const s = makeScripter(mapperText, { "Lane 1 source": 1, "Lane 2 source": 2, "Lane 3 source": 1, "Lane 3 min %": 100, "Lane 3 max %": 0 }, changed);
    feed(s, values);
    const one = decode(values, 14, 46), two = decode(values, 15, 47);
    const dedupe = a => a.filter((x, i) => i === 0 || x !== a[i - 1]);
    const same = (a, b) => a.length === b.length && a.every((x, i) => Math.abs(x - b[i]) < 1e-9);
    expect(same(lane(s, 1), dedupe(one)), "lane 1 follows channel 1 exactly (" + lane(s, 1).length + " moves)");
    expect(same(lane(s, 2), dedupe(two)), "lane 2 follows channel 2 exactly (" + lane(s, 2).length + " moves)");
    expect(same(lane(s, 3), dedupe(one).map(x => 1 - x)), "Min above Max turns the movement upside down");
    expect(Math.max(...lane(s, 2)) === 1 && lane(s, 2)[lane(s, 2).length - 1] === 0, "the envelope reaches the top and ends on 0");
}
{
    const s = makeScripter(mapperText, { "Lane 1 source": 1, "Lane 1 min %": 20, "Lane 1 max %": 80 }, false);
    feed(s, pulses);
    const m = lane(s, 1);
    expect(m.length > 10 && m.every((x, i) => Math.abs(x - (i % 2 === 0 ? 0.8 : 0.2)) < 1e-9) && m.length % 2 === 0,
        "a pulse jumps the knob between Max and Min and ends at Min (" + m.length + " jumps)");
}
{
    const s = makeScripter(mapperText, { "Peaks MIDI channel": 9, "Lane 1 source": 1 }, false);
    feed(s, values);
    expect(s.out.targets.length === 0 && s.out.passed.length === values.length, "set to another channel it leaves channel 7 alone");
}
// 4. with other mappers on the same track, in both orders
{
    const other = [{ channel: 12, cc: 2, value: 64 }, { channel: 12, cc: 34, value: 0 }, { channel: 16, cc: 3, value: 100 }, { channel: 16, cc: 35, value: 0 }];
    const mixed = [...other, ...values.slice(0, 400)];
    for (const order of [[mapperText, tetradText, hillsideText], [hillsideText, tetradText, mapperText]]) {
        const names = ["Lane 1 source"];
        const chain = [];
        let next = null;
        for (let i = order.length - 1; i >= 0; --i) {
            const downstream = next;
            const s = makeScripter(order[i], { [names[0]]: 1 }, false, downstream ? e => {
                const { ControlChange } = downstream.sandbox;
                downstream.sandbox.HandleMIDI(new ControlChange({ channel: e.channel, number: e.number, value: e.value }));
            } : null);
            chain.unshift(s);
            next = s;
        }
        feed(chain[0], mixed);
        expect(chain.every(s => s.out.targets.length > 0), "all three mappers move their own knobs");
        expect(chain[chain.length - 1].out.passed.length === 0, "and every plugin's CC is taken by its own mapper");
    }
}

console.log(failures === 0 ? "mapper tests: " + checks + " checks passed" : "mapper tests: " + failures + " of " + checks + " FAILED");
process.exit(failures === 0 ? 0 : 1);
