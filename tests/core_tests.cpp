// Unit tests for the JUCE-free core: file browser model + slice engine.
#include "../Source/core/BrowserModel.h"
#include "../Source/core/SliceEngine.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#include <set>

using namespace echoscape;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void touch (const fs::path& p, std::size_t bytes = 10)
{
    fs::create_directories (p.parent_path());
    std::ofstream (p) << std::string (bytes, 'x');
}

static void testBrowser()
{
    const auto tmp = fs::temp_directory_path() / "ls_browser_test";
    fs::remove_all (tmp);
    const auto media = tmp / "media";
    const auto internal = media / "az01-internal";
    const auto usb = media / "MY USB";

    touch (internal / "Samples" / "Drums" / "Kick 2.wav");
    touch (internal / "Samples" / "Drums" / "Kick 10.wav");
    touch (internal / "Samples" / "Drums" / "kick 1.WAV");
    touch (internal / "Samples" / "Drums" / "notes.txt");
    touch (internal / "Samples" / "Drums" / ".hidden.wav");
    touch (internal / "Samples" / "Loops" / "Slushwave Loop 90bpm.aif");
    touch (internal / ".Trash" / "Kick old.wav");
    touch (usb / "Packs" / "PlugnB" / "Dreamy Keys Loop.flac");
    touch (usb / "Packs" / "PlugnB" / "Dreamy Pad.mp3");
    fs::create_directories (internal / "Samples" / "Empty");

    BrowserModel m;
    m.configureDrives ({ media }, {}, false);

    // drives
    CHECK (m.drives().size() == 2);
    CHECK (m.drives()[0].label == "Internal");     // internal first
    CHECK (m.drives()[1].label == "MY USB");

    // listing
    CHECK (m.open (internal / "Samples" / "Drums"));
    const auto& e = m.entries();
    CHECK (e.size() == 3);                           // txt + hidden filtered
    if (e.size() == 3)
    {
        CHECK (e[0].name == "kick 1.WAV");           // natural, case-insensitive
        CHECK (e[1].name == "Kick 2.wav");
        CHECK (e[2].name == "Kick 10.wav");
    }
    m.setShowAllFiles (true); m.refresh();
    CHECK (m.entries().size() == 4);
    m.setShowAllFiles (false); m.refresh();

    CHECK (m.displayPath (m.currentDir()) == "Internal / Samples / Drums");
    CHECK (m.currentRoot() == internal);

    // folders first
    CHECK (m.open (internal / "Samples"));
    CHECK (m.entries().size() == 3 && m.entries()[0].isFolder);

    // up stops at drive root, back works
    CHECK (m.goUp());
    CHECK (m.currentDir() == internal);
    CHECK (! m.canGoUp());
    CHECK (! m.goUp());
    CHECK (m.goBack());
    CHECK (m.currentDir() == internal / "Samples");

    CHECK (! m.open (tmp / "does-not-exist"));
    CHECK (m.open (fs::path ((internal / "Samples").string() + "/")));   // trailing slash
    CHECK (m.currentDir() == internal / "Samples");

    // search
    auto r = BrowserModel::searchUnder (internal, "kick");
    CHECK (r.size() == 3);                           // .Trash and .hidden skipped
    r = BrowserModel::searchUnder (usb, "dreamy loop");
    CHECK (r.size() == 1 && r[0].name == "Dreamy Keys Loop.flac");
    r = BrowserModel::searchUnder (internal, "drums");
    CHECK (r.size() == 1 && r[0].isFolder);
    std::atomic<bool> cancel { true };
    CHECK (BrowserModel::searchUnder (internal, "kick", &cancel).empty());
    CHECK (BrowserModel::searchUnder (internal, "   ").empty());

    // places round-trip
    const auto kick = internal / "Samples" / "Drums" / "Kick 2.wav";
    m.toggleFavourite (internal / "Samples" / "Loops");
    m.pushRecent (kick);
    m.pushRecent (usb / "Packs" / "PlugnB" / "Dreamy Pad.mp3");
    m.pushRecent (kick);                             // dedupe, move to front
    CHECK (m.recents().size() == 2 && m.recents()[0] == kick);
    CHECK (m.isFavourite (internal / "Samples" / "Loops"));
    const auto placesFile = tmp / "cfg" / "places.txt";
    CHECK (m.savePlaces (placesFile));

    BrowserModel m2;
    m2.configureDrives ({ media }, {}, false);
    CHECK (m2.loadPlaces (placesFile));
    CHECK (m2.favourites().size() == 1);
    CHECK (m2.recents().size() == 2 && m2.recents()[0] == kick);
    CHECK (m2.lastFolder() == internal / "Samples");
    m2.toggleFavourite (internal / "Samples" / "Loops");
    CHECK (m2.favourites().empty());

    fs::remove (kick);
    CHECK (BrowserModel::entriesFor (m2.recents()).size() == 1);  // missing skipped

    for (int i = 0; i < 40; ++i) m.pushRecent (tmp / ("f" + std::to_string (i) + ".wav"));
    CHECK (m.recents().size() == BrowserModel::kMaxRecents);

    CHECK (BrowserModel::isAudioFile ("a.AIFF") && ! BrowserModel::isAudioFile ("a.xpm"));
    CHECK (BrowserModel::naturalCompare ("Loop 007", "Loop 8") < 0);

    fs::remove_all (tmp);
}

static void testSliceEngine()
{
    const double sr = 48000, bpm = 120;
    // one bar (4 beats) at 120 bpm = 2 s
    SampleData sd;
    sd.sampleRate = sr;
    sd.channels.assign (1, std::vector<float> (96000));
    for (std::size_t i = 0; i < 96000; ++i) sd.channels[0][i] = (float) i / 96000.0f;

    SliceTrack t;
    t.setSample (&sd);
    SliceTrack::RenderParams p;
    p.numSlices = 16; p.loopBeats = 4;

    std::vector<float> L (96000, 0.0f), R (96000, 0.0f);
    t.render (L.data(), R.data(), 96000, 0.0, bpm, sr, true, p);

    // identity pattern at matching tempo reproduces the loop (away from fades)
    double maxErr = 0;
    for (int i = 0; i < 96000; ++i)
    {
        const int inStep = i % 6000;
        if (inStep < 200 || inStep > 5800) continue;
        maxErr = std::max (maxErr, (double) std::abs (L[(size_t) i] - sd.channels[0][(size_t) i]));
    }
    CHECK (maxErr < 1e-3);
    CHECK (t.playingStep() == 15);

    // slice swap: step 0 plays slice 5
    t.setSlice (0, 5);
    std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
    t.render (L.data(), R.data(), 6000, 0.0, bpm, sr, true, p);
    CHECK (std::abs (L[3000] - sd.channels[0][5 * 6000 + 3000]) < 1e-3);

    // reverse
    t.setSlice (0, 0); t.setFlags (0, kReverse);
    std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
    t.render (L.data(), R.data(), 6000, 0.0, bpm, sr, true, p);
    CHECK (L[1000] > L[4000]);

    // stutter repeats the first half of the slice
    t.setFlags (0, kStutter);
    std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
    t.render (L.data(), R.data(), 6000, 0.0, bpm, sr, true, p);
    CHECK (std::abs (L[1500] - L[4500]) < 1e-3);

    // tempo change keeps it in sync: at 60 bpm a step is twice as long
    t.resetPattern();
    std::vector<float> L2 (12000, 0.0f), R2 (12000, 0.0f);
    t.render (L2.data(), R2.data(), 12000, 0.0, 60, sr, true, p);
    CHECK (std::abs (L2[6000] - sd.channels[0][3000]) < 1e-3);

    // not playing / muted -> silence
    std::fill (L.begin(), L.end(), 0.0f);
    t.render (L.data(), L.data(), 1000, 0.0, bpm, sr, false, p);
    CHECK (L[500] == 0.0f && t.playingStep() == -1);
    p.mute = true;
    t.render (L.data(), L.data(), 1000, 0.0, bpm, sr, true, p);
    CHECK (L[500] == 0.0f);
    p.mute = false;

    // negative ppq (pre-roll) must not crash and lands on a valid step
    t.render (L.data(), R.data(), 1000, -0.37, bpm, sr, true, p);
    CHECK (t.playingStep() >= 0 && t.playingStep() < 16);

    // scramble is a permutation, randomize stays in range
    std::mt19937 rng (42);
    t.scramble (16, rng);
    std::set<int> seen;
    for (int i = 0; i < 16; ++i) seen.insert (t.getSlice (i));
    CHECK (seen.size() == 16);
    t.randomize (8, 1.0f, 0.5f, 0.5f, rng);
    bool inRange = true;
    for (int i = 0; i < 8; ++i) inRange &= (t.getSlice (i) >= 0 && t.getSlice (i) < 8 && t.getFlags (i) <= 3);
    CHECK (inRange);

    // serialize round-trip
    const auto s = t.serialize();
    SliceTrack t2;
    CHECK (t2.deserialize (s));
    CHECK (t2.serialize() == s);
    CHECK (! t2.deserialize ("garbage"));
    CHECK (t2.serialize() == s);        // unchanged after failed parse

    // bar guessing
    CHECK (SliceTrack::guessBars (2.0, 120) == 1);
    CHECK (SliceTrack::guessBars (8.0, 120) == 4);
    CHECK (SliceTrack::guessBars (10.67, 90) == 4);
    CHECK (SliceTrack::guessBars (5.33, 90) == 2);
}

int main()
{
    testBrowser();
    testSliceEngine();
    std::printf ("%d/%d checks passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
