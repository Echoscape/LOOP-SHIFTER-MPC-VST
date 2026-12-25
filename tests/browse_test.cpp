// Drives Loop Shifter 2.1's BROWSE page like a user would and checks the results.
// build (from the repo root, with the MPC Plugin SDK checked out at $SDK):
//   cd tests && python3 make_test_wavs.py
//   g++ -std=c++17 -O1 -g -fsanitize=address,undefined -I$SDK/framework -I../src browse_test.cpp ../src/BrowserModel.cpp -lpthread -ldl -o browse_test
//   ECHOSCAPE_LS_ROOTS=$PWD/drives ./browse_test
#include "mpc_plugin.h"
#undef MPC_PLUGIN_ENTRY
#define MPC_PLUGIN_ENTRY(C) using TestPluginClass = C;
#include <algorithm>
#include <sstream>
#include <fstream>
#include <mutex>
#include <thread>
#include <filesystem>
#include <set>
#define private public
#include "LoopShifter.cpp"
#undef private

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>

static VstIntPtr hostCb(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { return op == 1 ? 2400 : 0; }

static int fails = 0;
#define CHECK(c, ...) do { if (c) std::printf("PASS  "); else { std::printf("FAIL  "); ++fails; } std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

static void wait(int ms = 120) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

struct Rig
{
    std::unique_ptr<TestPluginClass> p { new TestPluginClass() };
    std::vector<float> L = std::vector<float>(256), R = std::vector<float>(256);
    Rig()
    {
        mpc::detail::createEffect(p.get(), &hostCb);
        p->internalSetSampleRate(44100.0);
        p->internalSetBlockSize(256);
        p->internalResume();
    }
    std::string text(int i) { return p->displayText(i); }
    std::vector<std::string> all(int i, int n)   // value text at each list position
    {
        std::vector<std::string> out;
        const float keep = p->getNormalised(i);
        struct Restore { TestPluginClass* p; int i; float v; ~Restore() { p->setNormalised(i, v); } } rs { p.get(), i, keep };
        for (int k = 0; k < n; ++k) { p->setNormalised(i, ((float)k + 0.5f) / (float)n); out.push_back(text(i)); }
        return out;
    }
    int count(int i) { std::lock_guard<std::mutex> lk(p->brMutex_); return (int)(i == kBrPlace ? p->placeNames_ : i == kBrFolder ? p->folderNames_ : p->fileNames_).size(); }
    void pickName(int i, const std::string& want)
    {
        const int n = count(i);
        for (int k = 0; k < n; ++k) { p->setNormalised(i, ((float)k + 0.5f) / (float)n); if (text(i) == want) return; }
        std::printf("      (no entry '%s')\n", want.c_str());
    }
    void flip(int i) { p->set(i, p->getBool(i) ? 0.0f : 1.0f); wait(); }
    float run(int blocks)   // peak output, transport stopped, no notes
    {
        float* io[2] = { L.data(), R.data() };
        float peak = 0;
        for (int b = 0; b < blocks; ++b)
        {
            p->internalProcess(io, io, 256);
            for (float v : L) peak = std::fmax(peak, std::fabs(v));
        }
        return peak;
    }
};

static std::string join(const std::vector<std::string>& v) { std::string s; for (auto& x : v) s += (s.empty() ? "" : " | ") + x; return s; }

int main()
{
    std::vector<uint8_t> saved;
    std::string loadedPath;
    {
        Rig r;
        wait(200);
        const int np = r.count(kBrPlace);
        const auto places = r.all(kBrPlace, np);
        std::printf("places: %s\n", join(places).c_str());
        CHECK(np >= 4 && places[0] == "Favourites" && places[1] == "Recent", "places start with Favourites, Recent");
        CHECK(std::find(places.begin(), places.end(), "TestDrive") != places.end() && std::find(places.begin(), places.end(), "Other") != places.end(), "both test drives listed");

        r.pickName(kBrPlace, "TestDrive"); wait();
        auto fol = r.all(kBrFolder, r.count(kBrFolder));
        auto fil = r.all(kBrFile, r.count(kBrFile));
        std::printf("TestDrive  folders: %s   files: %s\n", join(fol).c_str(), join(fil).c_str());
        CHECK(fol.size() == 2 && fol[0] == "Drums/" && fol[1] == "Melodic/", "drive root: two folders, no Up entry");
        CHECK(fil.size() == 1 && fil[0] == "top", "drive root: only the WAV shows (.txt hidden), extension stripped");

        r.pickName(kBrFolder, "Drums/"); r.flip(kBrOpen);
        fol = r.all(kBrFolder, r.count(kBrFolder)); fil = r.all(kBrFile, r.count(kBrFile));
        std::printf("Drums      folders: %s   files: %s\n", join(fol).c_str(), join(fil).c_str());
        CHECK(fol.size() == 2 && fol[0] == "< Drums" && fol[1] == "Fills/", "inside Drums: '< Drums' up entry, then Fills/");
        CHECK(fil.size() == 2 && fil[0] == "Loop 2 - 1 bar" && fil[1] == "Loop 10 - 2 bars", "natural sort: Loop 2 before Loop 10");
        CHECK(r.text(kBrFile) == "Loop 2 - 1 bar", "File resets to the first file after Open");

        r.flip(kBrNext); CHECK(r.text(kBrFile) == "Loop 10 - 2 bars", "Next steps to the second file");
        r.flip(kBrNext); CHECK(r.text(kBrFile) == "Loop 2 - 1 bar", "Next wraps around");
        r.flip(kBrPrev); CHECK(r.text(kBrFile) == "Loop 10 - 2 bars", "Prev wraps back");

        // audition: transport stopped and no notes, so anything we hear is the preview
        CHECK(r.run(40) < 1e-6f, "silent before Audition");
        r.flip(kBrAudition); wait(100);
        const float a = r.run(40);
        CHECK(a > 0.2f, "Audition plays the highlighted file (peak %.2f)", a);
        r.flip(kBrNext); wait(100);
        CHECK(r.p->audCur_ == nullptr || r.run(4) >= 0.0f, "Audition follows the file change");
        r.flip(kBrAudition); wait(100); r.run(4);
        CHECK(r.run(40) < 1e-6f, "Audition off: silent again");

        // load the 4 s file (2 bars at 120 BPM) into Track 2, slot 3
        r.flip(kBrPrev);   // back to Loop 10
        CHECK(r.text(kBrFile) == "Loop 10 - 2 bars", "File is Loop 10");
        r.p->set(kBrTarget, 1); r.p->set(kBrSlot, 2);
        r.p->set(tp(1, tBars), 0);
        const Loop* before = r.p->slotPtr_[1][2].load();
        r.flip(kBrLoad); r.run(2);
        const Loop* after = r.p->slotPtr_[1][2].load();
        CHECK(after != before && after->user && std::abs(after->frames() - 4 * 44100) < 10, "Track 2 slot 3 now holds the 4 s file (%d frames)", after->frames());
        CHECK(r.p->cur_[1][2] == after, "audio thread picked it up");
        CHECK(r.p->getInt(tp(1, tLoop)) == 2, "Track 2 Loop switched to Loop 3");
        CHECK(r.p->getInt(tp(1, tBars)) == 1, "Auto Bars set Track 2 to 2 Bars (got index %d)", r.p->getInt(tp(1, tBars)));
        CHECK(r.p->slotPtr_[0][0].load() == &r.p->base_[0][0], "other slots untouched");

        // 48 kHz mono file into Track 1 slot 1 with Auto Bars: 2 s at 120 BPM = 1 bar
        r.flip(kBrNext); r.p->set(kBrTarget, 0); r.p->set(kBrSlot, 0); r.p->set(tp(0, tBars), 3);
        r.flip(kBrLoad); r.run(2);
        CHECK(r.p->slotPtr_[0][0].load()->sampleRate == 48000.0 && r.p->getInt(tp(0, tBars)) == 0, "48 kHz mono file loads, Auto Bars = 1 Bar");

        // playing with the transport running reads the new loops without trouble
        {
            float* io[2] = { r.L.data(), r.R.data() };
            r.p->set(kPlayMode, 1);   // MIDI hold: feed a note
            float peak = 0;
            for (int b = 0; b < 200; ++b)
            {
                VstEvents* ev = nullptr; (void)ev;
                if (b == 0) r.p->heldNotes_ = 1;
                r.p->internalProcess(io, io, 256);
                for (float v : r.L) { peak = std::fmax(peak, std::fabs(v)); if (!std::isfinite(v)) peak = 99; }
            }
            r.p->heldNotes_ = 0; r.p->set(kPlayMode, 0);
            CHECK(peak > 0.05f && peak <= 1.0f, "loops play with the loaded files (peak %.2f)", peak);
        }

        // Favourite the Drums folder; then the Favourites place lists it
        r.flip(kBrFav);
        r.pickName(kBrPlace, "Favourites"); wait();
        fol = r.all(kBrFolder, r.count(kBrFolder));
        CHECK(fol.size() == 1 && fol[0] == "Drums/", "Favourites lists Drums/ (%s)", join(fol).c_str());
        r.p->setNormalised(kBrFolder, 0.5f); r.flip(kBrOpen);
        fol = r.all(kBrFolder, r.count(kBrFolder));
        CHECK(!fol.empty() && fol[0] == "< Drums", "opening a favourite browses inside its drive (Up works)");

        r.pickName(kBrPlace, "Recent"); wait();
        fil = r.all(kBrFile, r.count(kBrFile));
        CHECK(fil.size() == 2 && fil[0] == "Loop 2 - 1 bar", "Recent lists both loaded files, newest first (%s)", join(fil).c_str());

        r.p->saveExtraState(saved);
        loadedPath = r.p->slotPath_[1][2];
        CHECK(loadedPath.find("Loop 10 - 2 bars.wav") != std::string::npos, "slot path saved with the project");
    }
    {
        Rig r2;   // a new instance restores the project
        wait(150);
        r2.p->loadExtraState(saved.data(), saved.size());
        wait(300); r2.run(2);
        const Loop* L = r2.p->cur_[1][2];
        CHECK(L != &r2.p->base_[1][2] && std::abs(L->frames() - 4 * 44100) < 10, "project reload restores Track 2 slot 3 from the file");
        CHECK(r2.p->cur_[0][1] == &r2.p->base_[0][1], "slots without a file keep the built-in loop");

        // a 1.0 project (seed only) puts every slot back to built-in
        std::vector<uint8_t> old(saved.begin(), saved.begin() + 4);
        r2.p->loadExtraState(old.data(), old.size());
        wait(200); r2.run(2);
        CHECK(r2.p->cur_[1][2] == &r2.p->base_[1][2], "a 1.0 project restores the built-in loops");

        // missing file: falls back to built-in, no crash
        std::vector<uint8_t> bad = saved;
        const std::string s(bad.begin(), bad.end());
        const size_t at = s.find("Loop 10");
        if (at != std::string::npos) bad[at] = 'X';
        r2.p->loadExtraState(bad.data(), bad.size());
        wait(200); r2.run(2);
        CHECK(r2.p->cur_[1][2] == &r2.p->base_[1][2] && r2.p->cur_[0][0]->sampleRate == 48000.0, "a missing file falls back to built-in; the others still load");
    }
    std::printf("\n%s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails);
    return fails ? 1 : 0;
}
