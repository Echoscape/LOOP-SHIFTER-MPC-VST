// The pad corners and the mod matrix (2.3), and that a 2.2 project sounds exactly as it did.
//   g++ -std=c++17 -O2 -I<sdk>/framework -Isrc tests/pads_test.cpp src/BrowserModel.cpp -o pads_test -lpthread -ldl && ./pads_test [loop-shifter-2.2.so]
#include "mpc_plugin.h"
#include "dsp/mpe.h"
#include <algorithm>
#include <chrono>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#define private public
#include "../src/LoopShifter.cpp"
#undef private

static int bad = 0;
static void check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); std::fflush(stdout); bad += !ok; }
static mpc::MidiEvent ev(int a, int b, int c, int at = 0) { mpc::MidiEvent e; e.sampleOffset = at; e.size = 3; e.data[0] = (uint8_t)a; e.data[1] = (uint8_t)b; e.data[2] = (uint8_t)c; return e; }
using Midi = std::vector<mpc::MidiEvent>;

struct Rig
{
    LoopShifter p; double ppq = 0; std::vector<float> out; bool playing = true;
    Rig() { p.prepare(44100, 256); p.reset(); }
    void run(int blocks, Midi midi = {})
    {
        static float L[256], R[256]; float* o[2] = { L, R };
        for (int b = 0; b < blocks; ++b)
        {
            mpc::ProcessContext c; c.outputs = o; c.numOutputs = 2; c.numFrames = 256; c.sampleRate = 44100;
            c.transport.valid = c.transport.ppqValid = c.transport.tempoValid = true; c.transport.playing = playing; c.transport.bpm = 120; c.transport.ppqPos = ppq;
            c.midi = midi.data(); c.numMidiEvents = b == 0 ? (int)midi.size() : 0;
            p.process(c);
            for (int i = 0; i < 256; ++i) { if (!std::isfinite(L[i]) || std::fabs(L[i]) > 1.0f) { std::puts("FAIL bad sample"); std::exit(1); } out.push_back(L[i]); }
            if (playing) ppq += 256 * 2.0 / 44100;
        }
    }
    Midi at(int ch, double x, double y) { const int b = 8192 + (int)(x * 170); return { ev(0xE0 | ch, b & 127, b >> 7), ev(0xB0 | ch, 74, (int)std::lround(64 + y * 63)) }; }
    void hit(int ch, int note, double x, double y, int blocks = 4) { auto m = at(ch, x, y); m.push_back(ev(0x90 | ch, note, 100)); run(blocks, m); }
    void move(int ch, double x, double y, int blocks = 30) { run(blocks, at(ch, x, y)); }
    void lift(int ch, int note, int blocks = 4) { run(blocks, { ev(0x80 | ch, note, 0) }); }
    void cable(int c, int from, int to, float amt) { p.set(kCable + 3 * c, (float)from); p.set(kCable + 3 * c + 1, (float)to); p.set(kCable + 3 * c + 2, amt); }
    int count(std::function<bool(const LoopShifter::StepPlan&, int, int)> f) { int n = 0; for (int t = 0; t < 4; ++t) for (int s = 0; s < 16; ++s) n += f(p.planStep(t, s, 16), t, s); return n; }
    double level(size_t from) { double s = 0; for (size_t i = from; i < out.size(); ++i) s += out[i] * out[i]; return std::sqrt(s / (double)std::max<size_t>(1, out.size() - from)); }
};
using Plan = const LoopShifter::StepPlan&;
static auto moved = [](Plan q, int, int s) { return q.slice != s; };
static auto rev = [](Plan q, int, int) { return q.rev; };
static auto gap = [](Plan q, int, int) { return q.gap; };
static auto reps = [](Plan q, int, int) { return q.reps > 1; };
static auto plainStep = [](Plan q, int, int s) { return q.slice == s && !q.gap && !q.rev && q.reps == 1 && q.pitch == 0 && q.gain == 1; };

int main(int argc, char** argv)
{
    setenv("MPC_PLUGIN_FOLDER", "/tmp/ls_plugfolder", 1); std::filesystem::create_directories("/tmp/ls_plugfolder");
    {   // Hit, on the untouched loops: pad C
        Rig r; auto& p = r.p; p.set(kPads, 1); r.run(4);
        check(p.padShow_ == 1, "pads on: ready");
        r.hit(1, 36, 0, 0); check(p.variation_ == 0 && r.count(plainStep) == 64 && p.padShow_ == 1, "the middle of pad C plays the loops untouched"); r.lift(1, 36);
        r.hit(1, 36, -.8, .8); check(r.count(moved) > 45 && !r.count(rev) && !r.count(gap) && p.padShow_ == 2, "top left shuffles: " + std::to_string(r.count(moved)) + " of 64 slices"); r.lift(1, 36);
        check(r.count(plainStep) == 64 && p.padShow_ == 1, "lifted: back to the loops as they were");
        r.hit(2, 36, .8, .8); check(r.count(reps) > 40 && !r.count(moved), "top right repeats: " + std::to_string(r.count(reps))); r.lift(2, 36);
        r.hit(3, 36, -.8, -.8); check(r.count(rev) == 64 && !r.count(moved), "low left turns every slice round"); r.move(3, .8, .8); check(r.count(rev) == 64, "Hit keeps the corner while the finger moves"); r.lift(3, 36);
        r.hit(4, 36, .8, -.8); int first = 0; for (int t = 0; t < 4; ++t) first += p.planStep(t, 0, 16).gap; check(r.count(gap) > 28 && first == 0, "low right thins out, but never the bar's first step: " + std::to_string(r.count(gap))); r.lift(4, 36);
        r.hit(5, 41, -.8, -.8); check(p.variation_ == 5 && r.count(rev) == 64 && r.count(moved) > 3, "on another pad the twist comes on top of its remix");
        r.hit(6, 38, .8, .8); check(p.variation_ == 2 && r.count(rev) < 64 && r.count(reps) > 40, "a second pad takes over"); r.lift(6, 38); check(r.count(rev) == 64, "and hands back when lifted"); r.lift(5, 41);
        p.set(kKeep + 1, 1); r.hit(7, 36, -.8, -.8); check(r.count(rev) == 48, "a loop on Keep is not twisted"); p.set(kKeep + 1, 0); r.lift(7, 36);
        p.set(kCorner, xOctUp); r.hit(1, 36, -.8, .8); check(r.count([](Plan q, int, int) { return q.pitch == 12; }) == 64, "Octave Up"); p.set(kCorner, xOctDown); r.run(2); check(r.count([](Plan q, int, int) { return q.pitch == -12; }) == 64, "Octave Down, swapped while held"); r.lift(1, 36);
        p.set(kCorner, xOriginal); r.hit(1, 43, -.8, .8); check(p.variation_ == 7 && r.count(plainStep) == 64, "Original plays the loops untouched on any pad"); r.lift(1, 43); check(r.count(plainStep) < 64, "until it is lifted");
        p.set(kCorner, xFreeze); r.run(37); r.hit(1, 36, -.8, .8, 1); std::set<int> s[4]; for (int t = 0; t < 4; ++t) for (int k = 0; k < 16; ++k) s[t].insert(p.planStep(t, k, 16).slice); check(s[0].size() == 1 && s[2].size() == 1, "Freeze repeats one slice"); r.lift(1, 36);
        p.set(kCorner, xNothing); r.hit(1, 36, -.8, .8); check(r.count(plainStep) == 64, "Nothing does nothing"); r.lift(1, 36);
        r.hit(1, 36, -.8, -.8); r.p.reset(); check(r.count(plainStep) == 64 && p.lead_ < 0, "nothing hangs after a reset");
        r.hit(1, 36, -.8, -.8); p.set(kPads, 0); r.run(2); check(r.count(plainStep) == 64 && p.padShow_ == 0, "switched off while held: back at once"); r.hit(2, 36, -.8, -.8); check(r.count(plainStep) == 64, "pads off: a corner changes nothing");
    }
    {   // stopped: the pad starts the loops, already twisted, also if its place arrives just after the note
        Rig r; auto& p = r.p; r.playing = false; p.set(kPads, 1); r.run(3); check(r.level(0) == 0, "silent while the MPC is stopped");
        r.hit(1, 36, -.8, -.8, 1); check(p.tracks_[0].voice[p.tracks_[0].cur].rate < 0, "stopped: the first slice is already backwards"); r.lift(1, 36, 40);
        auto m = r.at(2, -.8, -.8); m[0].sampleOffset = m[1].sampleOffset = 60; m.insert(m.begin(), ev(0x92, 36, 100)); r.run(1, m); check(p.tracks_[0].voice[p.tracks_[0].cur].rate < 0, "also when the place comes 60 samples late"); r.lift(2, 36, 400);
        const size_t z = r.out.size(); r.run(400); check(r.level(z) < 1e-3, "quiet once lifted");
    }
    {   // Slide
        Rig r; auto& p = r.p; p.set(kPads, 1); p.set(kPadStyle, 1); r.run(2); r.hit(1, 36, 0, 0); check(r.count(plainStep) == 64, "slide: the middle is untouched");
        r.move(1, -.4, -.4); const int half = r.count(rev); r.move(1, -1, -1); const int all = r.count(rev); check(half > 12 && half < 50 && all > 60, "further out, more slices turn round: " + std::to_string(half) + ", " + std::to_string(all));
        r.move(1, 0, -1); check(r.count(rev) > 12 && r.count(gap) > 6, "between two corners there is some of both"); r.move(1, 0, 0); check(r.count(plainStep) == 64, "and back in the middle none"); r.lift(1, 36);
    }
    {   // cables
        auto play = [](std::function<void(Rig&)> f, Midi m = {}) { Rig r; f(r); r.run(345, m); return r.out; };
        const auto dry = play([](Rig&) {});
        int same = 0; for (int f = 1; f < kSources; ++f) for (int d = 1; d < kTargets; ++d) if (f != sPadX && f != sPadY) same += play([&](Rig& r) { r.p.set(kVariation, 3); r.cable(0, f, d, d == dDensity ? -100.0f : 100.0f); }, { ev(0xB0, 1, 127), ev(0xD0, 110, 0) }) == play([](Rig& r) { r.p.set(kVariation, 3); });
        check(same == 0, "every source moves every target (" + std::to_string(same) + " did nothing)");
        check(play([](Rig& r) { r.cable(0, sLfo1, dVolume, 0); r.cable(1, sLfo1, 0, 90); r.cable(2, 0, dWild, 90); }) == dry, "half a cable, or one at 0, changes nothing");
        Rig a, b; b.cable(0, sLfo1, dTune, 100); b.cable(1, sLfo2, dShuffle, 100); b.run(50); b.cable(0, 0, 0, 50); b.cable(1, 0, 0, 50); b.run(2); a.run(52);
        bool raw = b.p.modRate_ == 1.0; for (float m : b.p.mod_) raw &= m == 0; for (int t = 0; t < 4; ++t) for (int s = 0; s < 16; ++s) { const auto q = a.p.planStep(t, s, 16), w = b.p.planStep(t, s, 16); raw &= q.slice == w.slice && q.rev == w.rev && q.gap == w.gap && q.reps == w.reps; } check(raw, "unplugged, everything is back where it was");
        Rig v; v.cable(0, sWheel, dVolume, -100); v.run(50, { ev(0xB0, 1, 127) }); v.p.set(kDelayFb, 0); for (int t = 0; t < 4; ++t) { v.p.set(tp(t, tDelay), 0); v.p.set(tp(t, tReverb), 0); } v.run(1500); const size_t z = v.out.size(); v.run(100); check(v.level(z) < 1e-4 && v.p.get(tp(0, tLevel)) == 0, "Mod Wheel into Volume closes it, and the knobs don't move");
        Rig d; for (int t = 0; t < 4; ++t) d.p.set(tp(t, tMute), 1); d.cable(0, sBeat, dLoop2, -100); d.run(1); float top = 0, low = 1; for (int i = 0; i < 345; ++i) { d.run(1); top = std::max(top, d.p.beatEnv_ * 2.4f); if (i > 20) low = std::min(low, d.p.beatEnv_ * 2.4f); } check(top > .7f && low < .35f, "Loop 1 Beat pumps with the drums, also when they are muted: " + std::to_string(low) + " to " + std::to_string(top));
        Rig l; l.cable(0, sLfo2, dReverse, 100); l.run(345); int agree = 0; for (auto& t : l.p.tracks_) agree += t.heard == 0xffff; check(agree == 4, "the picture shows what each step last played");
        Rig e; int k = 0; for (int f = 1; f < kSources; ++f) for (int t = 1; t < kTargets; ++t) { e.cable(k % kCables, f, t, (f + t) & 1 ? 100.f : -100.f); ++k; e.p.set(kLfo, (float)(k % 7)); e.p.set(kLfo + 3, (float)(k % 8)); if (k == 60) e.p.set(kPads, 1); e.run(12, { ev(0xB0, 1, (k * 13) & 127), ev(0xD0, (k * 29) & 127, 0), ev(0x91, 36 + k % 40, 100), ev(0x81, 35 + k % 40, 0) }); }
        const auto t0 = std::chrono::steady_clock::now(); e.run(1723); const double with = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        Rig n; const auto t1 = std::chrono::steady_clock::now(); n.run(1723); std::printf("     ten seconds: %.0f ms with six cables and pads, %.0f ms without\n", with, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count());
    }
    if (argc > 1)
    {   // against 2.2, through the plugin interface
        void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL); auto entry = lib ? (AEffect* (*)(audioMasterCallback))dlsym(lib, "VSTPluginMain") : nullptr; check(entry != nullptr, "loads 2.2"); if (!entry) return 1;
        static VstTimeInfo now; now.sampleRate = 44100; now.tempo = 124;
        auto host = [](AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) -> VstIntPtr { return op == audioMasterVersion ? 2400 : op == audioMasterGetTime ? (VstIntPtr)&now : 0; };
        auto up = [](AEffect* f) { f->dispatcher(f, effOpen, 0, 0, nullptr, 0); f->dispatcher(f, effSetSampleRate, 0, 0, nullptr, 44100); f->dispatcher(f, effSetBlockSize, 0, 256, nullptr, 0); f->dispatcher(f, effMainsChanged, 0, 1, nullptr, 0); return f; };
        auto play = [&](AEffect* f, bool rolling) {
            std::vector<float> out; now.ppqPos = 0;
            for (int b = 0; b < 700; ++b)
            {
                now.flags = kVstTempoValid | kVstPpqPosValid | (rolling ? kVstTransportPlaying : 0);
                float L[256] = {}, R[256] = {}; float* o[2] = { L, R };
                VstMidiEvent m[3] = {}; struct { VstInt32 n; VstIntPtr r; VstEvent* e[3]; } list = { 0, 0, {} };
                auto add = [&](int a, int c, int d, int at) { auto& x = m[list.n]; x.type = kVstMidiType; x.byteSize = sizeof x; x.deltaFrames = at; x.midiData[0] = (char)a; x.midiData[1] = (char)c; x.midiData[2] = (char)d; list.e[list.n++] = (VstEvent*)&x; };
                if (b % 70 == 5) add(0x90 | (b / 70) % 3, 36 + b / 70, 90, 77); if (b % 70 == 60) add(0x80 | (b / 70) % 3, 36 + b / 70, 0, 10); if (b == 150) add(0xB0, 1, 90, 3); if (b == 170) add(0xE0, 0, 90, 3); if (b == 180) add(0xD0, 90, 0, 3); if (b == 190) add(0xB0, 74, 90, 3);
                if (list.n) f->dispatcher(f, effProcessEvents, 0, 0, &list, 0);
                if (b == 200) f->setParameter(f, 9, 1.0f); if (b == 300) f->setParameter(f, tp(0, tFilter), .2f); if (b == 400) f->setParameter(f, kWild, .9f); if (b == 500) f->setParameter(f, kEvolve, .7f);
                f->processReplacing(f, o, o, 256); if (rolling) now.ppqPos += 256.0 / 44100 * now.tempo / 60; out.insert(out.end(), L, L + 256); out.insert(out.end(), R, R + 256);
            }
            return out; };
        int same = 0, sound = 0;
        for (int k = 0; k < 10; ++k)
        {
            AEffect* a = up(entry(host)); a->dispatcher(a, effSetProgram, 0, k % 5, nullptr, 0); a->setParameter(a, kLoopSync, (float)(k / 5)); a->setParameter(a, tp(1, tTune), .3f); a->setParameter(a, tp(2, tBars), 1.0f / 3); a->setParameter(a, tp(3, tPitch), .5f); a->setParameter(a, tp(0, tDensity), .8f);
            void* d = nullptr; const VstIntPtr n = a->dispatcher(a, effGetChunk, 0, 0, &d, 0); std::vector<char> c((char*)d, (char*)d + n);
            AEffect *x = up(entry(host)), *y = up(VSTPluginMain(host)); for (auto* f : { x, y }) f->dispatcher(f, effSetChunk, 0, (VstIntPtr)c.size(), c.data(), 0);
            const auto p = play(x, k & 1), q = play(y, k & 1); float top = 0; for (float v : p) top = std::max(top, std::fabs(v)); same += p == q; sound += top > .1f;
            for (auto* f : { a, x, y }) f->dispatcher(f, effClose, 0, 0, nullptr, 0);
        }
        check(same == 10 && sound == 10, "ten 2.2 projects sound identical, sample for sample (" + std::to_string(same) + ", " + std::to_string(sound) + " with sound)");
        AEffect *f = up(VSTPluginMain(host)), *y = up(VSTPluginMain(host)); std::vector<float> want; for (int i = kFirst23; i < f->numParams; ++i) if (i < kPadShow || i > kPadPress) f->setParameter(f, i, .6f); for (int i = 0; i < f->numParams; ++i) want.push_back(f->getParameter(f, i));
        void* d = nullptr; const VstIntPtr n = f->dispatcher(f, effGetChunk, 0, 0, &d, 0); std::vector<char> c((char*)d, (char*)d + n); y->dispatcher(y, effSetChunk, 0, (VstIntPtr)c.size(), c.data(), 0);
        bool ok = true; for (int i = kFirst23; i < f->numParams; ++i) if (i < kPadShow || i > kPadPress) ok &= std::fabs(y->getParameter(y, i) - want[(size_t)i]) < 1e-5; check(ok, "a 2.3 project keeps its pads and cables");
        y->dispatcher(y, effSetProgram, 0, 2, nullptr, 0); check(y->getParameter(y, kPads) == f->getParameter(f, kPads) && y->getParameter(y, kCable) == want[kCable], "a program leaves them alone"); for (auto* g : { f, y }) g->dispatcher(g, effClose, 0, 0, nullptr, 0);
    }
    std::puts(bad ? "FAILED" : "ok"); return bad != 0;
}
