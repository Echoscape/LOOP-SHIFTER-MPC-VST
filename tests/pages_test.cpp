// Drives Loop Shifter 2.2's pages the way an MPC's screen does: every tap arrives as two presses, and every value the plugin
// reports is written straight back. Optional argument: a 2.1 build, which must sound the same and whose project must load.
// build (from tests/, with the MPC Plugin SDK checked out at $SDK, after make_test_wavs.py):
//   g++ -std=c++17 -O1 -g -fsanitize=address,undefined -I$SDK/framework -I../src pages_test.cpp ../src/BrowserModel.cpp -lpthread -ldl -o pages_test
//   ECHOSCAPE_LS_ROOTS=$PWD/drives ./pages_test [loop-shifter-2.1.so]
#include "mpc_plugin.h"
#include <algorithm>
#include <chrono>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#define private public
#include "../src/LoopShifter.cpp"
#undef private

static VstTimeInfo now;
static std::atomic<int> reports[kNumParams];
static std::atomic<int> total { 0 };
static VstIntPtr host(AEffect* e, VstInt32 op, VstInt32 i, VstIntPtr, void*, float v)
{
    if (op == audioMasterVersion) return 2400;
    if (op == audioMasterGetTime) return (VstIntPtr)&now;
    if (op == audioMasterAutomate && i >= 0 && i < kNumParams) { ++reports[i]; ++total; e->setParameter(e, i, v); }
    return 0;
}
static int bad = 0;
static void check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); bad += !ok; }
static void wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

struct Out { std::vector<float> l, r; };
static void play(AEffect* e, double beats, Out* out = nullptr, bool rolling = true)
{
    float l[256], r[256]; float* io[2] = { l, r };
    const int blocks = (int)(beats * 60.0 / now.tempo * 44100.0 / 256.0);
    for (int b = 0; b < blocks; ++b)
    {
        now.flags = kVstTempoValid | kVstPpqPosValid | (rolling ? kVstTransportPlaying : 0);
        e->processReplacing(e, io, io, 256);
        if (rolling) now.ppqPos += 256.0 / 44100.0 * now.tempo / 60.0;
        if (out) { out->l.insert(out->l.end(), l, l + 256); out->r.insert(out->r.end(), r, r + 256); }
    }
}
static AEffect* start(AEffect* e)
{
    e->dispatcher(e, effOpen, 0, 0, nullptr, 0); e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, 44100);
    e->dispatcher(e, effSetBlockSize, 0, 256, nullptr, 0); e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0);
    return e;
}
static std::string text(AEffect* e, int i) { char s[64] = {}; e->dispatcher(e, effGetParamDisplay, i, 0, s, 0); return s; }
static void press(AEffect* e, int i) { e->setParameter(e, i, 1); e->setParameter(e, i, 0); }
static void tap(AEffect* e, int i) { press(e, i); wait(90); press(e, i); play(e, 0.2, nullptr, false); wait(260); play(e, 0.2, nullptr, false); wait(200); }
static void note(AEffect* e, int n, int v)
{
    VstMidiEvent m {}; m.type = kVstMidiType; m.byteSize = sizeof m; m.midiData[0] = (char)0x90; m.midiData[1] = (char)n; m.midiData[2] = (char)v;
    VstEvents ev {}; ev.numEvents = 1; ev.events[0] = (VstEvent*)&m; e->dispatcher(e, effProcessEvents, 0, 0, &ev, 0);
}
static int row(AEffect* e, const std::string& want) { for (int r = 0; r < kRows; ++r) if (text(e, kRowText + r) == want) return r; return -1; }

int main(int argc, char** argv)
{
    now.tempo = 120; now.sampleRate = 44100;
    AEffect* e = VSTPluginMain(host);
    auto& d = *static_cast<LoopShifter*>(static_cast<mpc::Plugin*>(e->object));
    start(e);
    check(text(e, kBarText) == "Bar 1 of 1", "a loop that hasn't played yet says bar 1 of 1");
    wait(200); check(reports[kPlayhead] + reports[kColour] == 0, "the slices report nothing before the first audio block");
    play(e, 0.2, nullptr, false); wait(400);

    // ---- the picture
    auto shownAs = [&](int c) { return d.getInt(kColour + c) == d.viewColour_[c] && d.getInt(kShape + c) == d.viewShape_[c]; };
    int same = 0; for (int c = 0; c < kCells; ++c) same += shownAs(c);
    check(same == kCells, "all 64 slices are on the screen");
    e->setParameter(e, kVariation, 0); play(e, 0.2, nullptr, false); wait(400);
    same = 0; for (int c = 0; c < kCells; ++c) same += d.getInt(kColour + c) == 1 + (c % 16) * 3;
    check(same == kCells, "Original shows every slice in its own place");
    e->setParameter(e, kVariation, d.param(kVariation).toNormalised(3)); play(e, 0.2, nullptr, false); wait(400);
    same = 0; for (int c = 0; c < kCells; ++c) same += d.getInt(kColour + c) == 1 + (c % 16) * 3;
    check(same < kCells - 4, "a remix moves slices (" + std::to_string(kCells - same) + " of 64)");
    e->setParameter(e, kKeep, 1); play(e, 0.2, nullptr, false); wait(400);
    same = 0; for (int c = 0; c < 16; ++c) same += d.getInt(kColour + c) == 1 + c * 3;
    check(same == 16, "Keep puts loop 1 back as it was");
    e->setParameter(e, kKeep, 0);
    auto moved = [&]() { int n = 0; for (int c = 0; c < kCells; ++c) n += d.getInt(kColour + c) != 1 + (c % 16) * 3; return n; };
    e->setParameter(e, kWild, 0); play(e, 0.2, nullptr, false); wait(400); const int calm = moved();
    e->setParameter(e, kWild, 1); play(e, 0.2, nullptr, false); wait(400); const int wild = moved();
    e->setParameter(e, kWild, 0.5f); play(e, 0.2, nullptr, false); wait(400); const int half = moved();
    check(calm == 0 && wild > half && half > 0, "Wild 0 / 50 / 100 moves " + std::to_string(calm) + " / " + std::to_string(half) + " / " + std::to_string(wild) + " slices");
    wait(300); total = 0; play(e, 1, nullptr, false); wait(500); check(total == 0, "nothing is reported while nothing changes");

    // ---- playing
    now.ppqPos = 0; std::set<int> heads; int before = total;
    for (int i = 0; i < 48; ++i) { play(e, 1.0 / 12); wait(42); heads.insert(d.getInt(kPlayhead)); }
    check(heads.count(1) && heads.count(16) && heads.size() >= 16, "the playhead visits all 16 steps");
    std::printf("     %d reports in one bar at 120 BPM\n", total - before);
    e->setParameter(e, tp(1, tBars), d.param(tp(1, tBars)).toNormalised(1)); now.ppqPos = 5; play(e, 0.5); wait(300);
    check(text(e, kBarText + 1) == "Bar 2 of 2" && text(e, kBarText) == "Bar 1 of 1", "a two-bar loop shows its second bar: " + text(e, kBarText + 1));
    e->setParameter(e, tp(1, tBars), 0); play(e, 0.2, nullptr, false); wait(100); check(d.getInt(kPlayhead) == 0, "the playhead goes when the MPC stops");

    // ---- remix buttons and pads
    const uint32_t s0 = d.seedBase_; tap(e, kNewRemix); const uint32_t s1 = d.seedBase_;
    check(s1 == s0 * 2654435761u + 12345u, "one tap on New Remixes makes one new set");
    tap(e, kNewRemix); tap(e, kBackRemix); check(d.seedBase_ == s1, "Last Remixes brings the last set back");
    tap(e, kBackRemix); check(d.seedBase_ == s0, "and the one before it");
    tap(e, kBackRemix); check(d.seedBase_ == s0, "and stops there");
    reports[kVariation] = 0; note(e, 36 + 7, 100); play(e, 0.2, nullptr, false); note(e, 36 + 7, 0); wait(100);
    check(d.getInt(kVariation) == 7 && d.variation_ == 7 && reports[kVariation] > 0, "a pad moves the lit tile");
    note(e, 36, 100); note(e, 36, 0); play(e, 0.2, nullptr, false); wait(100); tap(e, kNewRemix);
    check(d.getInt(kVariation) == 1, "New Remixes from Original goes to remix 1, so you hear one");

    // ---- the LOAD page
    check(text(e, kPathText) == "Where are your loops?", "LOAD opens on the places");
    check(text(e, kSlotText) == "Drums 1" && text(e, kSlotText + 15) == "Perc 4", "slots carry the built-in names");
    tap(e, kSlotTap); check(text(e, kPathText) == "Pick a loop first" && d.slotPath_[0][0].empty(), "a slot tapped with nothing chosen says so");
    int r = row(e, "TestDrive"); check(r >= 0 && d.getInt(kRowIcon + std::max(r, 0)) == rFolder, "the drive is in the list");
    tap(e, kRowTap + std::max(r, 0)); check(row(e, "Drums") >= 0 && text(e, kPathText) != "Pick a loop first", "a tap opens it");
    tap(e, kRowTap + std::max(row(e, "Drums"), 0)); r = row(e, "Loop 10 - 2 bars");
    check(row(e, "Fills") == 0 && r > 0 && text(e, kPathText) == "Drums", "one tap opens one folder: folders first, then loops");
    tap(e, kStarTap); check(d.getBool(kStarOn), "the star lights"); tap(e, kStarTap); check(!d.getBool(kStarOn), "and goes out");
    tap(e, kRowTap + std::max(r, 0)); check(d.getInt(kRowIcon + std::max(r, 0)) == rChosen, "a tapped loop is marked");
    e->setParameter(e, kBrAudition, 1); wait(150); check(d.audPtr_.load() != nullptr, "Listen plays it"); e->setParameter(e, kBrAudition, 0);
    tap(e, kSlotTap + 1 * kSlots + 2);
    check(text(e, kSlotText + 6) == "Loop 10 - ~" && d.getInt(tp(1, tLoop)) == 2 && d.getInt(tp(1, tBars)) == 1, "a slot tap loads it, plays it and sets two bars");
    check(text(e, kPathText) == "Loaded: Loop 2, slot 3" && text(e, kLoopText + 1) == "Loop 10 - 2 ~", "and says so");
    tap(e, kListUp); check(row(e, "Drums") >= 0, "Up goes up one folder"); tap(e, kListUp); check(text(e, kPathText) == "Where are your loops?", "then back to the places");
    r = row(e, "Built-in loop"); tap(e, kRowTap + std::max(r, 0)); tap(e, kSlotTap + 6);
    check(text(e, kSlotText + 6) == "Bass 3" && d.slotPtr_[1][2].load() == &d.base_[1][2], "the built-in loop can be put back");

    // ---- 2.1
    if (argc > 1)
    {
        void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
        auto entry = lib ? (AEffect* (*)(audioMasterCallback))dlsym(lib, "VSTPluginMain") : nullptr;
        check(entry != nullptr, "loads the 2.1 build"); if (!entry) return 1;
        for (int prog = 0; prog < 5; ++prog)
        {
            AEffect* o = start(entry(host)); AEffect* n = start(VSTPluginMain(host));
            o->dispatcher(o, effSetProgram, 0, prog, nullptr, 0);
            void* chunk = nullptr; const VstIntPtr size = o->dispatcher(o, effGetChunk, 0, 0, &chunk, 0);
            n->dispatcher(n, effSetChunk, 0, size, chunk, 0);
            Out a, b; now.ppqPos = 0; play(o, 16, &a); now.ppqPos = 0; play(n, 16, &b);
            check(a.l == b.l && a.r == b.r, "a 2.1 project sounds the same, program " + std::to_string(prog + 1));
            o->dispatcher(o, effClose, 0, 0, nullptr, 0); n->dispatcher(n, effClose, 0, 0, nullptr, 0);
        }
    }
    e->dispatcher(e, effClose, 0, 0, nullptr, 0);
    std::printf("\n%s\n", bad ? "FAILED" : "all passed");
    return bad != 0;
}
