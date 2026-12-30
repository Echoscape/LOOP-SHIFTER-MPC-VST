// Loop Shifter - 4-track loop remixer / sequencer instrument for MPC standalone. By ECHOSCAPE.
//
// SPDX-License-Identifier: MIT
//
// WHAT IT DOES
//   Four loop tracks, each cut into 16th-note slices and replayed by a step sequencer that
//   follows the MPC's tempo. Per-track amounts decide how far the remix goes:
//     Shuffle  - steps play a different slice of the loop
//     Reverse  - slices play backwards
//     Density  - fewer steps play (gaps)
//     Pitch    - steps jump by octaves / fifths
//     Dynamics - random step volume
//     Repeat   - ratchets (2, 3 or 4 retriggers inside a step)
//   Each VARIATION (12, one per note name) is a fixed random table, so a remix is repeatable and
//   the knobs morph it smoothly. "Orig" (note C) is always the untouched loop.
//   EVOLVE re-rolls a few steps every cycle so the remix keeps drifting.
//   REMIX (switch, any flip) re-rolls every variation.
//
//   Per track: loop slot, length in bars, tune, level, pan, mute, filter (LP <- 0 -> HP), crush,
//   delay send, reverb send. Global: tempo-synced ping-pong delay, reverb, swing, output.
//
// BROWSE (2.1)
//   Load any WAV from the MPC's drives into any track's loop slot, without leaving the plugin.
//   Place (drive / Favourites / Recent / Plugin Loops), Folder + Open to move around, File to pick,
//   Prev / Next to step, Audition to hear it, Load To + Slot + Load to put it in, Auto Bars to set
//   the track's length from the file and the tempo. Loaded files are saved with the project.
//   All file work happens on a worker thread; the audio thread only swaps pointers.
//
// PAGES (2.2)
//   The remix is drawn as coloured slices, 16 to a bar: colour = where in the loop the slice came from, shape = how loud
//   it is, whether it runs backwards and how often it repeats, blank = a gap. drawView() (audio thread) works it out with the
//   sequencer's own planStep(), screenLoop() (its own thread) tells the MPC what changed. Skin: skin/build_skins.py.
//   Wild scales every remix amount, Keep leaves a track alone, New / Last Remixes step through the sets of variations.
//
// PADS AND CABLES (2.3)
//   MPCe Pads: while a pad is held, the corner it was struck in (Hit) or the finger's place on it (Slide) twists the remix:
//   shuffled, backwards, repeating, thinned out and so on. planStep() adds it, so the slice picture shows it too.
//   Six cables form a mod matrix: a source, a target and an amount each. Both are off until switched on, and then
//   nothing about the sound differs from 2.2 (tests/pads_test.cpp compares them sample by sample).
//
// LOOPS
//   Built-in loops are synthesized at load (120 BPM, 1 bar, A minor):
//     Track 1 drums, Track 2 bass, Track 3 chords, Track 4 percussion / plucks - 4 slots each.
//   Your own loops replace them: Content/Loops/Track1/1.wav ... Track4/4.wav (any WAV format;
//   mixed to mono, max 16 s). Set the track's Bars to the loop's length.
//
// MIDI (the MPC track feeding this instrument)
//   Note name picks the variation: C = Orig, C# = Var 1 ... B = Var 11 (any octave).
//   Play Mode "MIDI Hold": the loops play only while a note is held (start from the top).
//   Play Mode "Transport": the loops play whenever the MPC plays, locked to the bar; while the MPC
//   is stopped, holding a pad plays them from the top (audition).

#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/mpe.h"
#include "dsp/wav.h"

#include "BrowserModel.h"
#include "mpce_pads.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace mpc::dsp;

namespace {

constexpr int    kTracks       = 4;
constexpr int    kSlots        = 4;
constexpr int    kMaxSteps     = 128;      // 8 bars of 16ths
constexpr int    kVariations   = 12;
constexpr double kSR           = 44100.0;  // MPC host rate is fixed (host contract)
constexpr int    kMaxLoopSecs  = 16;
constexpr float  kFadeMs       = 2.5f;

// ---- Parameters (ORDER IS PERMANENT: append only) ------------------------------------------
enum Global
{
    kOutput = 0,     // harmless parameter 0 (the MPC nudges it on load)
    kVariation,
    kEvolve,
    kPlayMode,
    kSwing,
    kLoopSync,
    kDelayTime,
    kDelayFb,
    kVerbSize,
    kRemix,
    kNumGlobals
};

enum TrackParam
{
    tLoop = 0, tBars, tTune, tLevel, tPan, tMute,
    tShuffle, tReverse, tDensity, tPitch, tDynamics, tRepeat,
    tFilter, tCrush, tDelay, tReverb,
    kPerTrack
};

// 2.1: the BROWSE page (appended after the track parameters)
enum BrowseParam
{
    kBrPlace = kNumGlobals + kTracks * kPerTrack,
    kBrFolder, kBrOpen, kBrFav,
    kBrFile, kBrPrev, kBrNext, kBrAudition,
    kBrTarget, kBrSlot, kBrLoad, kBrAutoBars,
    kFirst22
};

// 2.2: the picture pages (appended after BROWSE). "Tap" = a button that acts once per tap.
// "Shown" = a value the plugin sets so that a picture or a line of text on the screen follows it.
constexpr int kCells   = kTracks * 16;     // the slice view: 4 tracks x the 16 steps of one bar
constexpr int kRows    = 6;                // lines in the LOAD page's list
constexpr int kColours = 49;               // 0 = gap, then 16 slice colours x (as is, up, down)
constexpr int kShapes  = 81;               // 0 = nothing, then 5 loudnesses x hit/held x forwards/backwards x 1-4 repeats
enum PageParam
{
    kWild = kFirst22,                      // scales every remix amount; 50% = the amounts as set
    kKeep,                                 // x4: this track plays its loop untouched
    kNewRemix = kKeep + kTracks,           // tap
    kBackRemix,                            // tap
    kPlayhead,                             // shown: 0 = stopped, 1-16
    kBarText,                              // x4 shown text
    kLoopText = kBarText + kTracks,        // x4 shown text
    kColour = kLoopText + kTracks,         // x64 shown
    kShape = kColour + kCells,             // x64 shown
    kRowTap = kShape + kCells,             // x6 tap
    kRowText = kRowTap + kRows,            // x6 shown text
    kRowIcon = kRowText + kRows,           // x6 shown: a RowKind
    kListUp = kRowIcon + kRows,            // tap
    kListBack, kListMore,                  // tap: one screenful of the list
    kPathText,                             // shown text
    kSlotTap,                              // x16 tap: load the highlighted file into this slot
    kSlotText = kSlotTap + kTracks * kSlots,
    kStarTap = kSlotText + kTracks * kSlots,
    kStarOn,                               // shown
    kFirst23
};

// 2.3: pad corners and the mod matrix (appended after the pages; the SDK's own MPE parameters come last of all)
constexpr int kCables = 6, kModFrames = 32;
enum PadParam
{
    kPads = kFirst23,                      // the one switch
    kPadStyle,                             // 0 = Hit, 1 = Slide
    kCorner,                               // x4: a Twist; top left, top right, low left, low right
    kPadShow = kCorner + 4,                // shown: 0 = off, 1 = ready, 2-5 = the corner held
    kPadX, kPadY, kPadPress,               // shown
    kLfo,                                  // x2: shape, rate
    kCable = kLfo + 4,                     // x6: from, to, amount
    kNumParams = kCable + 3 * kCables
};
enum Twist { xNothing = 0, xShuffle, xReverse, xRepeat, xThin, xOctUp, xOctDown, xFreeze, xOriginal, kTwists };
const std::vector<std::string> kTwistNames { "Nothing", "Shuffle", "Reverse", "Repeat", "Thin Out", "Octave Up", "Octave Down", "Freeze", "Original" };
enum Source { sOff = 0, sLfo1, sLfo2, sBar, sBeat, sRandom, sPress, sPadX, sPadY, sWheel, kSources };
const std::vector<std::string> kSourceNames { "Off", "LFO 1", "LFO 2", "Bar", "Loop 1 Beat", "Step Random", "Pad Press", "Pad Left-Right", "Pad Up-Down", "Mod Wheel" };
enum Target { dOff = 0, dVolume, dLoop1, dLoop2, dLoop3, dLoop4, dTune, dFilter, dCrush, dEcho, dReverb, dWild, dShuffle, dReverse, dDensity, dRepeat, kTargets };
const std::vector<std::string> kTargetNames { "Off", "Volume", "Loop 1", "Loop 2", "Loop 3", "Loop 4", "Tune", "Filter", "Crush", "Echo", "Reverb", "Wild", "Shuffle", "Reverse", "Density", "Repeat" };
const std::vector<std::string> kLfoShapes { "Sine", "Triangle", "Ramp Up", "Ramp Down", "Square", "Random", "Drift" };
const std::vector<std::string> kLfoRates { "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars", "8 Bars" };
constexpr double kLfoBeats[] = { 0.25, 0.5, 1, 2, 4, 8, 16, 32 };
inline float hash01(int64_t n, uint32_t salt) { uint32_t h = (uint32_t)(n * 2654435761LL) ^ salt; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16; return (float)(h >> 8) / 16777215.0f; }
// An LFO is worked out from the song position alone, so a loop sounds the same every time round. -1..1
inline float lfo(int shape, double beats, double ppq, uint32_t salt)
{
    const double at = ppq / beats; const int64_t n = (int64_t)std::floor(at); const float x = (float)(at - (double)n);
    switch (shape)
    {
        case 0: return std::sin(x * 6.2831853f);
        case 1: return x < 0.25f ? 4 * x : x < 0.75f ? 2 - 4 * x : 4 * x - 4;
        case 2: return 2 * x - 1;
        case 3: return 1 - 2 * x;
        case 4: return x < 0.5f ? 1.0f : -1.0f;
        case 5: return hash01(n, salt) * 2 - 1;
        default: { const float a = hash01(n, salt), b = hash01(n + 1, salt), e = x * x * (3 - 2 * x); return (a + (b - a) * e) * 2 - 1; }
    }
}
enum RowKind { rNothing = 0, rFolder, rFile, rChosen, rKinds };
inline int tp(int track, int p) { return kNumGlobals + track * kPerTrack + p; }

constexpr int    kBarsValues[] = { 1, 2, 4, 8 };
constexpr double kDelayBeats[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };   // 1/16 1/8 1/8D 1/4 1/4D 1/2

// ---- tiny deterministic RNG -----------------------------------------------------------------
struct Rng
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }   // [0,1)
};

// ---- loop storage: mono int16 ----------------------------------------------------------------
struct Loop
{
    std::vector<int16_t> data;
    double sampleRate = kSR;
    bool user = false;
    static constexpr int kPeaks = 512;
    uint8_t peaks[kPeaks] = {};      // loudness along the loop, for the slice view
    void measure()
    {
        const size_t n = data.size();
        int top = 1;
        int raw[kPeaks] = {};
        for (int k = 0; k < kPeaks && n > 0; ++k)
        {
            const size_t a = n * (size_t)k / kPeaks, b = n * (size_t)(k + 1) / kPeaks;
            for (size_t i = a; i < b; ++i) raw[k] = std::max(raw[k], std::abs((int)data[i]));
            top = std::max(top, raw[k]);
        }
        for (int k = 0; k < kPeaks; ++k) peaks[k] = (uint8_t)(raw[k] * 255 / top);
    }
    int frames() const { return (int)data.size(); }
    inline float at(int i) const { return (float)data[(size_t)i] * (1.0f / 32768.0f); }
};

// ---- built-in loop synthesis (runs once at load, not realtime) -------------------------------
struct LoopSynth
{
    static constexpr double bpm = 120.0;
    static int barFrames() { return (int)(kSR * 60.0 / bpm * 4.0); }       // 88200
    static int stepFrames() { return barFrames() / 16; }

    static void store(const std::vector<float>& buf, Loop& out)
    {
        float peak = 1.0e-6f;
        for (float v : buf) peak = std::fmax(peak, std::fabs(v));
        const float g = 0.8f / peak;
        out.data.resize(buf.size());
        for (size_t i = 0; i < buf.size(); ++i)
            out.data[i] = (int16_t)std::lrint(clamp(buf[i] * g, -1.0f, 1.0f) * 32767.0f);
        out.sampleRate = kSR;
        out.user = false;
        out.measure();
    }

    static void addKick(std::vector<float>& b, int at, float amp)
    {
        double ph = 0.0;
        for (int i = 0; i < 9000 && at + i < (int)b.size(); ++i)
        {
            const float t = (float)i / (float)kSR;
            const float f = 48.0f + 110.0f * std::exp(-t * 28.0f);
            ph += f / kSR;
            b[(size_t)(at + i)] += amp * std::sin((float)(ph * 2.0 * kPi)) * std::exp(-t * 6.5f);
        }
    }
    static void addNoise(std::vector<float>& b, int at, int len, float amp, float decay, float hp, Rng& r)
    {
        float lp = 0.0f;
        for (int i = 0; i < len && at + i < (int)b.size(); ++i)
        {
            const float t = (float)i / (float)kSR;
            const float n = r.uni() * 2.0f - 1.0f;
            lp += hp * (n - lp);
            b[(size_t)(at + i)] += amp * (n - lp) * std::exp(-t * decay);
        }
    }
    static void addSnare(std::vector<float>& b, int at, float amp, Rng& r)
    {
        for (int i = 0; i < 5000 && at + i < (int)b.size(); ++i)
        {
            const float t = (float)i / (float)kSR;
            b[(size_t)(at + i)] += amp * 0.5f * std::sin(2.0f * kPi * 190.0f * t) * std::exp(-t * 30.0f);
        }
        addNoise(b, at, 9000, amp * 0.7f, 22.0f, 0.25f, r);
    }
    static void addTone(std::vector<float>& b, int at, int len, float hz, float amp, int wave, float cutoff, float envDecay)
    {
        // wave 0 saw, 1 square, 2 sine, 3 pluck-ish (saw with fast filter env)
        double ph = 0.0;
        float lp1 = 0.0f, lp2 = 0.0f;
        for (int i = 0; i < len && at + i < (int)b.size(); ++i)
        {
            const float t = (float)i / (float)kSR;
            ph += hz / kSR; if (ph >= 1.0) ph -= 1.0;
            float x;
            if (wave == 0 || wave == 3) x = (float)(2.0 * ph - 1.0);
            else if (wave == 1)          x = ph < 0.5 ? 1.0f : -1.0f;
            else                         x = std::sin((float)(ph * 2.0 * kPi));
            float c = cutoff;
            if (wave == 3) c = cutoff * (0.15f + 0.85f * std::exp(-t * 18.0f));
            const float g = clamp(c / (float)kSR * 6.0f, 0.001f, 0.99f);
            lp1 += g * (x - lp1); lp2 += g * (lp1 - lp2);
            const float attack = std::fmin(1.0f, (float)i / 60.0f);
            const float rel = std::fmin(1.0f, (float)(len - i) / 200.0f);
            b[(size_t)(at + i)] += amp * lp2 * attack * rel * std::exp(-t * envDecay);
        }
    }

    static float note(int midi) { return 440.0f * std::pow(2.0f, (float)(midi - 69) / 12.0f); }

    static void make(int track, int slot, Loop& out)
    {
        const int N = barFrames(), S = stepFrames();
        std::vector<float> b((size_t)N, 0.0f);
        Rng r((uint32_t)(1000 + track * 31 + slot * 7));
        if (track == 0)   // ---- drums
        {
            static const char* pat[4][3] = {
                // kick, snare, hat (x = hit, o = soft)
                { "x...x...x...x...", "....x.......x...", "o.x.o.x.o.x.o.x." },
                { "x.....x...x.....", "....x.......x..o", "xoxoxoxoxoxoxoxo" },
                { "x..x..x...x..x..", "....x.....o.x...", "..x...x...x...x." },
                { "x...x..xx...x...", "....x..o....x.o.", "x.xxx.xxx.xxx.xx" } };
            for (int s = 0; s < 16; ++s)
            {
                if (pat[slot][0][s] == 'x') addKick(b, s * S, 1.0f);
                if (pat[slot][1][s] != '.') addSnare(b, s * S, pat[slot][1][s] == 'x' ? 0.8f : 0.35f, r);
                if (pat[slot][2][s] != '.') addNoise(b, s * S, 2500, pat[slot][2][s] == 'x' ? 0.35f : 0.18f, 90.0f, 0.6f, r);
            }
        }
        else if (track == 1)   // ---- bass (A minor), -1 = rest
        {
            static const int riff[4][16] = {
                { 33, -1, 33, 45, -1, 33, -1, 43, 33, -1, 33, 45, -1, 40, 43, -1 },
                { 33, 33, -1, 36, -1, 38, -1, 40, 33, 33, -1, 31, -1, 31, 33, -1 },
                { 33, -1, -1, 33, -1, -1, 33, -1, 29, -1, -1, 29, -1, 31, -1, 31 },
                { 45, 33, 45, 33, 43, 31, 43, 31, 41, 29, 41, 29, 40, 28, 40, 28 } };
            for (int s = 0; s < 16; ++s)
                if (riff[slot][s] >= 0)
                    addTone(b, s * S, (int)(S * 0.9), note(riff[slot][s]), 0.7f, slot == 3 ? 1 : 0, 900.0f, 3.0f);
        }
        else if (track == 2)   // ---- chords: Am F C G voicings, different rhythms
        {
            static const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 55, 60, 64 }, { 55, 59, 62 } };
            static const char* rhy[4] = { "x...............", "x..x..x...x..x..", "..x...x...x...x.", "x.......x......." };
            for (int s = 0; s < 16; ++s)
            {
                if (rhy[slot][s] != 'x') continue;
                const int ci = (slot == 0) ? 0 : (s / 4) % 4;
                int len = (slot == 0) ? N : (slot == 3 ? 8 * S : (int)(S * 1.5));
                if (s * S + len > N) len = N - s * S;
                for (int k = 0; k < 3; ++k)
                    addTone(b, s * S, len, note(chords[ci][k]), 0.25f, 0, slot == 0 ? 1800.0f : 2600.0f, slot == 0 ? 0.3f : 4.0f);
            }
        }
        else   // ---- percussion / plucks
        {
            if (slot == 0)   // shaker
                for (int s = 0; s < 16; ++s) addNoise(b, s * S, 3500, (s % 2) ? 0.3f : 0.15f, 40.0f, 0.8f, r);
            else if (slot == 1)   // clap + rim
            {
                for (int s : { 4, 12 }) for (int k = 0; k < 3; ++k) addNoise(b, s * S + k * 350, 5000, 0.5f, 25.0f, 0.3f, r);
                for (int s : { 3, 7, 10, 15 }) addTone(b, s * S, 1500, 1700.0f, 0.4f, 2, 8000.0f, 60.0f);
            }
            else if (slot == 2)   // arp pluck
            {
                static const int arp[16] = { 69, 72, 76, 81, 76, 72, 69, 72, 65, 69, 72, 77, 72, 69, 67, 71 };
                for (int s = 0; s < 16; ++s) addTone(b, s * S, (int)(S * 1.8), note(arp[s]), 0.35f, 3, 5000.0f, 9.0f);
            }
            else   // toms
            {
                static const int tom[16] = { 50, -1, -1, 47, -1, -1, 45, -1, -1, -1, 50, -1, 47, -1, 43, -1 };
                for (int s = 0; s < 16; ++s) if (tom[s] >= 0) addTone(b, s * S, 6000, note(tom[s]) * 0.5f, 0.7f, 2, 4000.0f, 12.0f);
            }
        }
        store(b, out);
    }
};

// ---- small DSP pieces -----------------------------------------------------------------------
struct Svf   // TPT state-variable filter, mono
{
    float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1.4f;
    bool hp = false;
    void reset() { ic1 = ic2 = 0.0f; }
    void set(float cutoff, float kk, bool highpass)
    {
        const float g = std::tan(kPi * clamp(cutoff, 15.0f, 19000.0f) / (float)kSR);
        k = kk; hp = highpass;
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline float process(float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        return hp ? x - k * v1 - v2 : v2;
    }
};

struct Comb
{
    std::vector<float> buf; int idx = 0; float store = 0.0f;
    void prepare(int n) { buf.assign((size_t)(n < 1 ? 1 : n), 0.0f); idx = 0; store = 0.0f; }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0f); store = 0.0f; }
    inline float process(float x, float fb, float damp)
    {
        const float o = buf[(size_t)idx];
        store = o + (store - o) * damp;
        buf[(size_t)idx] = x + store * fb;
        if (++idx >= (int)buf.size()) idx = 0;
        return o;
    }
};
struct Allpass
{
    std::vector<float> buf; int idx = 0;
    void prepare(int n) { buf.assign((size_t)(n < 1 ? 1 : n), 0.0f); idx = 0; }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0f); }
    inline float process(float x)
    {
        const float b = buf[(size_t)idx];
        buf[(size_t)idx] = x + b * 0.5f;
        if (++idx >= (int)buf.size()) idx = 0;
        return b - x;
    }
};

// One slice player. Two per track so a new slice can fade in while the old one fades out.
struct Voice
{
    bool   active = false;
    double pos = 0.0, rate = 1.0;        // position in loop frames; rate < 0 = reverse
    double lo = 0.0, hi = 0.0;           // slice bounds
    float  gain = 1.0f;
    float  env = 0.0f;                   // attack ramp 0..1
    float  release = 1.0f;               // 1 = playing, ramps to 0 when cut
    bool   releasing = false;
};

// Per-step random table for one track (values drawn once per variation; amounts are applied live)
struct StepRand { float shuffle, target, rev, gate, pitch, pitchPick, vel, rep, repPick; };

} // namespace

// =============================================================================================
class LoopShifter : public mpc::Plugin
{
public:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Loop Shifter";
        info.vendor       = "ECHOSCAPE";
        info.uniqueId     = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);   // must match plugin.json "uid"
        info.version      = 2300;
        info.isInstrument = true;
        info.numInputs    = 0;
        info.numOutputs   = 2;
        return info;
    }

    LoopShifter() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        addParam(floatParam ("output",    "Output",     -24.0f, 6.0f, 0.0f, "dB", 1));
        addParam(choiceParam("variation", "Variation",  { "Orig", "Var 1", "Var 2", "Var 3", "Var 4", "Var 5",
                                                          "Var 6", "Var 7", "Var 8", "Var 9", "Var 10", "Var 11" }, 1));
        addParam(floatParam ("evolve",    "Evolve",      0.0f, 100.0f, 0.0f, "%", 0));
        addParam(choiceParam("playmode",  "Play Mode",  { "Transport", "MIDI Hold" }, 0));
        addParam(floatParam ("swing",     "Swing",       0.0f, 100.0f, 0.0f, "%", 0));
        addParam(choiceParam("loopsync",  "Loop Sync",  { "Slice", "Repitch" }, 0));
        addParam(choiceParam("delaytime", "Delay Time", { "1/16", "1/8", "1/8 D", "1/4", "1/4 D", "1/2" }, 2));
        addParam(floatParam ("delayfb",   "Delay Fdbk",  0.0f, 90.0f, 40.0f, "%", 0));
        addParam(floatParam ("verbsize",  "Verb Size",   0.0f, 100.0f, 70.0f, "%", 0));
        addParam(boolParam  ("remix",     "Remix",      false));

        static const float defLevel[kTracks]   = { 0.0f, -3.0f, -6.0f, -6.0f };
        static const float defPan[kTracks]     = { 0.0f, 0.0f, -20.0f, 25.0f };
        static const float defShuffle[kTracks] = { 25.0f, 15.0f, 10.0f, 35.0f };
        static const float defReverse[kTracks] = { 10.0f, 5.0f, 20.0f, 15.0f };
        static const float defRepeat[kTracks]  = { 15.0f, 0.0f, 0.0f, 20.0f };
        static const float defDelay[kTracks]   = { 0.0f, 0.0f, 25.0f, 30.0f };
        static const float defVerb[kTracks]    = { 5.0f, 0.0f, 35.0f, 20.0f };
        for (int t = 0; t < kTracks; ++t)
        {
            const std::string n = "T" + std::to_string(t + 1);
            const std::string id = "t" + std::to_string(t + 1) + "_";
            addParam(choiceParam((id + "loop").c_str(), (n + " Loop").c_str(),     { "Loop 1", "Loop 2", "Loop 3", "Loop 4" }, 0));
            addParam(choiceParam((id + "bars").c_str(), (n + " Bars").c_str(),     { "1 Bar", "2 Bars", "4 Bars", "8 Bars" }, 0));
            addParam(floatParam ((id + "tune").c_str(), (n + " Tune").c_str(),     -12.0f, 12.0f, 0.0f, "st", 0));
            addParam(floatParam ((id + "level").c_str(), (n + " Level").c_str(),    -48.0f, 6.0f, defLevel[t], "dB", 1));
            addParam(floatParam ((id + "pan").c_str(), (n + " Pan").c_str(),      -100.0f, 100.0f, defPan[t], "", 0));
            addParam(boolParam  ((id + "mute").c_str(), (n + " Mute").c_str(),     false));
            addParam(floatParam ((id + "shuffle").c_str(), (n + " Shuffle").c_str(),  0.0f, 100.0f, defShuffle[t], "%", 0));
            addParam(floatParam ((id + "reverse").c_str(), (n + " Reverse").c_str(),  0.0f, 100.0f, defReverse[t], "%", 0));
            addParam(floatParam ((id + "density").c_str(), (n + " Density").c_str(),  0.0f, 100.0f, 100.0f, "%", 0));
            addParam(floatParam ((id + "pitch").c_str(), (n + " Pitch").c_str(),    0.0f, 100.0f, 0.0f, "%", 0));
            addParam(floatParam ((id + "dynamics").c_str(), (n + " Dynamics").c_str(), 0.0f, 100.0f, 20.0f, "%", 0));
            addParam(floatParam ((id + "repeat").c_str(), (n + " Repeat").c_str(),   0.0f, 100.0f, defRepeat[t], "%", 0));
            addParam(floatParam ((id + "filter").c_str(), (n + " Filter").c_str(),   -100.0f, 100.0f, 0.0f, "", 0));
            addParam(floatParam ((id + "crush").c_str(), (n + " Crush").c_str(),    0.0f, 100.0f, 0.0f, "%", 0));
            addParam(floatParam ((id + "delay").c_str(), (n + " Delay").c_str(),    0.0f, 100.0f, defDelay[t], "%", 0));
            addParam(floatParam ((id + "reverb").c_str(), (n + " Reverb").c_str(),   0.0f, 100.0f, defVerb[t], "%", 0));
        }
        // ---- BROWSE page --------------------------------------------------------------------
        auto quiet = [](Param p) { p.automatable = false; return p; };
        addParam(quiet(floatParam("br_place",  "Place",    0.0f, 1.0f, 0.0f, "", 3)));
        addParam(quiet(floatParam("br_folder", "Folder",   0.0f, 1.0f, 0.0f, "", 3)));
        addParam(quiet(boolParam ("br_open",   "Open",     false)));
        addParam(quiet(boolParam ("br_fav",    "Favourite", false)));
        addParam(quiet(floatParam("br_file",   "File",     0.0f, 1.0f, 0.0f, "", 3)));
        addParam(quiet(boolParam ("br_prev",   "Prev",     false)));
        addParam(quiet(boolParam ("br_next",   "Next",     false)));
        addParam(quiet(boolParam ("br_audit",  "Audition", false)));
        addParam(quiet(choiceParam("br_target", "Load To", { "Track 1", "Track 2", "Track 3", "Track 4" }, 0)));
        addParam(quiet(choiceParam("br_slot",  "Slot",     { "Loop 1", "Loop 2", "Loop 3", "Loop 4" }, 0)));
        addParam(quiet(boolParam ("br_load",   "Load",     false)));
        addParam(quiet(boolParam ("br_autobars", "Auto Bars", true)));

        // ---- 2.2 pages ----------------------------------------------------------------------
        auto text = [&](const std::string& id, const std::string& name) { addParam(quiet(floatParam(id.c_str(), name.c_str(), 0.0f, 1.0f, 0.0f, "", 3))); };
        auto flag = [&](const std::string& id, const std::string& name) { addParam(quiet(boolParam(id.c_str(), name.c_str(), false))); };
        auto step = [&](const std::string& id, const std::string& name, int n) { addParam(quiet(intParam(id.c_str(), name.c_str(), 0, n - 1, 0))); };
        auto nth = [](const char* s, int i) { return s + std::to_string(i + 1); };
        addParam(floatParam("wild", "Wild", 0.0f, 100.0f, 50.0f, "%", 0));
        for (int t = 0; t < kTracks; ++t) addParam(boolParam(("t" + std::to_string(t + 1) + "_keep").c_str(), ("T" + std::to_string(t + 1) + " Keep").c_str(), false));
        flag("ui_new", "New Remixes");
        flag("ui_back", "Last Remixes");
        step("ui_step", "Playhead", 17);
        for (int t = 0; t < kTracks; ++t) text(nth("ui_bar", t), nth("Bar Text ", t));
        for (int t = 0; t < kTracks; ++t) text(nth("ui_loop", t), nth("Loop Text ", t));
        for (int c = 0; c < kCells; ++c) step(nth("ui_col", c), nth("Slice Colour ", c), kColours);
        for (int c = 0; c < kCells; ++c) step(nth("ui_shp", c), nth("Slice Shape ", c), kShapes);
        for (int r = 0; r < kRows; ++r) flag(nth("ui_row", r), nth("Row ", r));
        for (int r = 0; r < kRows; ++r) text(nth("ui_rowt", r), nth("Row Text ", r));
        for (int r = 0; r < kRows; ++r) step(nth("ui_rowi", r), nth("Row Icon ", r), rKinds);
        flag("ui_up", "Folder Up");
        flag("ui_pgback", "List Back");
        flag("ui_pgmore", "List More");
        text("ui_path", "Path Text");
        for (int k = 0; k < kTracks * kSlots; ++k) flag(nth("ui_put", k), nth("Load Slot ", k));
        for (int k = 0; k < kTracks * kSlots; ++k) text(nth("ui_slot", k), nth("Slot Text ", k));
        flag("ui_star", "Star Folder");
        flag("ui_staron", "Folder Starred");

        // ---- 2.3 pads and cables ------------------------------------------------------------
        addParam(boolParam  ("pads_on",   "MPCe Pads", false));
        addParam(choiceParam("pad_style", "Pad Style", { "Hit", "Slide" }, 0));
        static const char* const cornerId[4] = { "pad_tl", "pad_tr", "pad_ll", "pad_lr" };
        static const char* const cornerName[4] = { "Top Left", "Top Right", "Low Left", "Low Right" };
        static const int cornerJob[4] = { xShuffle, xRepeat, xReverse, xThin };
        for (int c = 0; c < 4; ++c) addParam(choiceParam(cornerId[c], cornerName[c], kTwistNames, cornerJob[c]));
        step("pad_corner", "Pad Corner", 6);
        addParam(quiet(intParam("pad_x", "Pad X", -100, 100, 0)));
        addParam(quiet(intParam("pad_y", "Pad Y", -100, 100, 0)));
        addParam(quiet(intParam("pad_press", "Pad Press", 0, 100, 0)));
        for (int l = 0; l < 2; ++l)
        {
            const std::string n = std::to_string(l + 1);
            addParam(choiceParam(("lfo" + n + "_shape").c_str(), ("LFO " + n + " Shape").c_str(), kLfoShapes, l ? 5 : 0));
            addParam(choiceParam(("lfo" + n + "_rate").c_str(), ("LFO " + n + " Rate").c_str(), kLfoRates, l ? 2 : 4));
        }
        for (int c = 0; c < kCables; ++c)
        {
            const std::string i = "cable" + std::to_string(c + 1), n = "Cable " + std::to_string(c + 1);
            addParam(choiceParam((i + "_from").c_str(), (n + " From").c_str(), kSourceNames, 0));
            addParam(choiceParam((i + "_to").c_str(), (n + " To").c_str(), kTargetNames, 0));
            addParam(floatParam((i + "_amount").c_str(), (n + " Amount").c_str(), -100.0f, 100.0f, 50.0f, "%", 0));
        }

        if (numParams() != kNumParams) mpc::log("LoopShifter: parameter count mismatch");
        enableMpe();

        loadLoops();
        for (int t = 0; t < kTracks; ++t)
            for (int s = 0; s < kSlots; ++s) { slotPtr_[t][s].store(&base_[t][s]); cur_[t][s] = &base_[t][s]; }
        reseed(0x5EED);
        addPrograms();
    }

    ~LoopShifter() override
    {
        quit_.store(true);
        if (screen_.joinable()) screen_.join();
        if (worker_.joinable()) worker_.join();
        audPtr_.store(nullptr);
        delete audOwned_;
        for (int t = 0; t < kTracks; ++t)
            for (int s = 0; s < kSlots; ++s) { slotPtr_[t][s].store(&base_[t][s]); delete owned_[t][s]; }
    }

    // -----------------------------------------------------------------------------------------
    void prepare(double /*sampleRate*/, int /*maxBlock*/) override
    {
        // The MPC runs at 44.1 kHz (host contract), so buffers are sized for that.
        delayL_.assign((size_t)(kSR * 2.1), 0.0f);
        delayR_.assign((size_t)(kSR * 2.1), 0.0f);
        static const int combT[4] = { 1116, 1277, 1422, 1557 };
        static const int apT[2] = { 556, 341 };
        for (int i = 0; i < 4; ++i) { combL_[i].prepare(combT[i]); combR_[i].prepare(combT[i] + 23); }
        for (int i = 0; i < 2; ++i) { apL_[i].prepare(apT[i]); apR_[i].prepare(apT[i] + 23); }
        fadeSamples_ = msToSamples(kFadeMs, kSR);
        smoothCoef_ = onePoleCoeff(15.0f, kSR);
        // the browser's worker starts with the first prepare, once the host is connected
        // (instances the MPC only creates to read the plugin's details never start one)
        if (!worker_.joinable()) worker_ = std::thread([this] { workerMain(); });
        if (!screen_.joinable()) screen_ = std::thread([this] { screenLoop(); });
    }

    void reset() override
    {
        for (auto& tr : tracks_)
        {
            for (auto& v : tr.voice) v = Voice();
            tr.svf.reset();
            tr.lastStep = -1;
            tr.crushHold = 0.0f; tr.crushCount = 0.0f;
            tr.ratchetLeft = 0;
        }
        std::fill(delayL_.begin(), delayL_.end(), 0.0f);
        std::fill(delayR_.begin(), delayR_.end(), 0.0f);
        delayW_ = 0;
        for (int i = 0; i < 4; ++i) { combL_[i].reset(); combR_[i].reset(); }
        for (int i = 0; i < 2; ++i) { apL_[i].reset(); apR_[i].reset(); }
        lastRemix_ = getBool(kRemix);
        lastVariationParam_ = getInt(kVariation);
        variation_ = lastVariationParam_;
        heldNotes_ = 0;
        holdClock_ = 0.0;
        lastCycle_ = -1;
        mpeIn_.reset(); letGo();
        beatEnv_ = pressure_ = 0.0f;
        outGain_ = dbToGain(get(kOutput));
        for (int t = 0; t < kTracks; ++t) { tracks_[t].gL = tracks_[t].gR = 0.0f; }
    }

    // -----------------------------------------------------------------------------------------
    void process(mpc::ProcessContext& ctx) override
    {
        inProcess_.store(true);
        // pick up loops the browser swapped in; a track whose loop changed drops its voices
        for (int t = 0; t < kTracks; ++t)
            for (int s = 0; s < kSlots; ++s)
            {
                const Loop* L = slotPtr_[t][s].load(std::memory_order_acquire);
                if (L != cur_[t][s]) { cur_[t][s] = L; for (auto& v : tracks_[t].voice) v.active = false; tracks_[t].ratchetLeft = 0; }
            }
        const Loop* aud = audPtr_.load(std::memory_order_acquire);
        if (aud != audCur_) { audCur_ = aud; audPos_ = 0.0; audEnv_ = 0.0f; }
        processInner(ctx);
        viewWait_ -= ctx.numFrames;
        if (viewWait_ <= 0) { viewWait_ = 2048; drawView(); }
        blockCount_.fetch_add(1);
        inProcess_.store(false);
    }

    // Buttons. The MPC sends one tap as two presses, 30-140 ms apart, so a press only counts when that button has been quiet
    // for a moment. The work itself is done later, by the audio thread (remixes) or the browser's worker (files).
    void parameterChanged(int index, float plain) override
    {
        const bool button = index == kNewRemix || index == kBackRemix || (index >= kRowTap && index < kRowText)
                         || (index >= kListUp && index <= kListMore) || (index >= kSlotTap && index < kSlotText) || index == kStarTap;
        if (!button) return;
        const bool on = plain >= 0.5f;
        const int b = index - kFirst22;
        const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        const bool quietBefore = now - lastTouch_[b].exchange(now) >= 250;
        if (!wasOn_[b].exchange(on) && on && quietBefore) tapped_[b].store(true);
    }
    bool takeTap(int index) { return tapped_[index - kFirst22].exchange(false); }

    void processInner(mpc::ProcessContext& ctx)
    {
        const auto& tr = ctx.transport;
        const double bpm = (tr.tempoValid && tr.bpm > 1.0) ? tr.bpm : 120.0;
        const double beatsPerSample = bpm / (60.0 * kSR);
        const bool midiHold = getInt(kPlayMode) == 1;

        // Remix switch: any flip re-rolls every variation
        const bool remix = getBool(kRemix);
        if (remix != lastRemix_) { lastRemix_ = remix; newRemixes(); }
        if (takeTap(kNewRemix)) { newRemixes(); if (variation_ == 0) pickVariation(1); }   // from Original there would be nothing to hear
        if (takeTap(kBackRemix) && pastKept_ > 0) { --pastKept_; reseed(past_[--pastCount_ % kPast]); }

        // Variation parameter changed -> follow it (MIDI notes can also change it)
        const int vp = getInt(kVariation);
        if (vp != lastVariationParam_) { lastVariationParam_ = vp; variation_ = vp; }

        readPads();
        readCables();
        updateBlockControls(bpm);
        bpmOut_.store((float)bpm, std::memory_order_relaxed);

        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        const float outTarget = dbToGain(get(kOutput));

        int ev = 0;
        double ppq = tr.ppqPos;
        const bool hostPlaying = tr.playing && tr.ppqValid;

        for (int i = 0; i < ctx.numFrames; ++i)
        {
            // ---- MIDI at this frame ------------------------------------------------------
            while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= i)
            {
                const mpc::MidiEvent& m = ctx.midi[ev++];
                if (mpeIn_.handle(m))       // where the finger is and how hard it presses
                {
                    const int ch = m.channel();
                    pads_.move(ch, mpeIn_.settings().isNoteChannel(ch) ? mpeIn_.bend(ch) : 0.0f, mpeIn_.slide(ch));
                    // the place can arrive just after the note: a pad that has only just started the loops starts them again, twisted
                    if (padsOn_ && setTwist() && heldNotes_ > 0 && (midiHold || !hostPlaying) && holdClock_ < 0.02 * bpm / 60.0)
                    { holdClock_ = 0.0; for (auto& t : tracks_) t.lastStep = -1; }
                    continue;
                }
                const int kind = m.data[0] & 0xF0;
                if (kind == 0xD0) pressure_ = (float)m.data[1] / 127.0f;
                else if (kind == 0xA0) pressure_ = (float)m.data[2] / 127.0f;
                else if (kind == 0xB0 && m.data[1] == 1) wheel_ = (float)m.data[2] / 127.0f;
                if (m.isNoteOn())
                {
                    padCh_ = m.channel();
                    if (padsOn_) { ++padNotes_[padCh_]; padAge_[padCh_] = ++padCount_; pads_.noteOn(padCh_); twist_[xFreeze] = 0.0f; }   // a new pad freezes a new slice
                    pickVariation(m.note() % 12);
                    if (heldNotes_ == 0 && (midiHold || !hostPlaying)) { holdClock_ = 0.0; for (auto& t : tracks_) t.lastStep = -1; }
                    ++heldNotes_;
                    if (padsOn_) setTwist();
                }
                else if (m.isNoteOff())
                {
                    if (heldNotes_ > 0) --heldNotes_;
                    const int ch = m.channel();
                    if (padNotes_[ch] > 0 && --padNotes_[ch] == 0) { pads_.noteOff(ch); padAge_[ch] = 0; setTwist(); }
                }
                else if (m.isAllNotesOff()) { heldNotes_ = 0; letGo(); }
            }

            // ---- clock -------------------------------------------------------------------
            bool running;
            double clock;   // in beats
            if (midiHold || !hostPlaying) { running = heldNotes_ > 0; clock = holdClock_; }   // pads audition when stopped
            else                          { running = true;            clock = ppq; }
            modBeat_ = running ? clock : modBeat_ + beatsPerSample;
            if (numPlugged_ > 0 && --modWait_ <= 0) { modWait_ = kModFrames; moveTargets(running); updateBlockControls(bpm); }

            if (running)
            {
                // Evolve once per 1-bar cycle
                const long cycle = (long)std::floor(clock / 4.0);
                if (cycle != lastCycle_) { if (lastCycle_ >= 0) evolve(); lastCycle_ = cycle; }

                for (int t = 0; t < kTracks; ++t) clockTrack(t, clock);
            }
            else
            {
                for (auto& t : tracks_) { t.lastStep = -1; for (auto& v : t.voice) if (v.active) cut(v); }
                lastCycle_ = -1;
            }

            // ---- render tracks -----------------------------------------------------------
            float mixL = 0.0f, mixR = 0.0f, sendD = 0.0f, sendV = 0.0f;
            for (int t = 0; t < kTracks; ++t)
            {
                Track& k = tracks_[t];
                float x = renderVoices(k);
                if (t == 0 && followBeat_) { const float a = std::fabs(x); beatEnv_ = a > beatEnv_ ? beatEnv_ + 0.02f * (a - beatEnv_) : beatEnv_ * 0.99985f; }
                if (k.filterOn) x = k.svf.process(x);
                if (k.crushMix > 0.0f)
                {
                    k.crushCount += 1.0f;
                    if (k.crushCount >= k.crushHold_) { k.crushCount -= k.crushHold_; k.crushHold = std::floor(x * k.crushLevels + 0.5f) / k.crushLevels; }
                    x += (k.crushHold - x) * k.crushMix;
                }
                k.gL += smoothCoef_ * (k.tgL - k.gL);
                k.gR += smoothCoef_ * (k.tgR - k.gR);
                const float l = x * k.gL, r = x * k.gR;
                mixL += l; mixR += r;
                const float mono = 0.5f * (l + r);
                sendD += mono * k.sendDelay;
                sendV += mono * k.sendVerb;
            }

            // ---- ping-pong delay ---------------------------------------------------------
            const int n = (int)delayL_.size();
            int rp = delayW_ - delaySamples_; if (rp < 0) rp += n;
            const float dl = delayL_[(size_t)rp], dr = delayR_[(size_t)rp];
            delayDamp_ += 0.35f * ((dr) - delayDamp_);           // gentle tone loss in the loop
            delayL_[(size_t)delayW_] = flushDenormal(sendD + delayDamp_ * delayFb_);
            delayR_[(size_t)delayW_] = flushDenormal(dl * delayFb_);
            if (++delayW_ >= n) delayW_ = 0;
            mixL += dl; mixR += dr;

            // ---- reverb --------------------------------------------------------------------
            if (sendV != 0.0f || verbTail_ > 0)
            {
                const float in = sendV * 0.02f;
                float vl = 0.0f, vr = 0.0f;
                for (int c = 0; c < 4; ++c) { vl += combL_[c].process(in, verbFb_, 0.3f); vr += combR_[c].process(in, verbFb_, 0.3f); }
                for (int a = 0; a < 2; ++a) { vl = apL_[a].process(vl); vr = apR_[a].process(vr); }
                mixL += vl * 1.5f; mixR += vr * 1.5f;
                verbTail_ = (sendV != 0.0f) ? (int)(kSR * 8) : verbTail_ - 1;
            }

            // ---- browser audition (plays the highlighted file, looping, at its own speed) ---
            if (audCur_ != nullptr && audCur_->frames() > 1)
            {
                const int fr = audCur_->frames();
                int i0 = (int)audPos_; if (i0 >= fr - 1) { audPos_ = 0.0; i0 = 0; }
                const float f = (float)(audPos_ - i0);
                const float x = audCur_->at(i0) + (audCur_->at(i0 + 1) - audCur_->at(i0)) * f;
                if (audEnv_ < 1.0f) audEnv_ = std::fmin(1.0f, audEnv_ + 1.0f / fadeSamples_);
                const float a = x * 0.7f * audEnv_;
                mixL += a; mixR += a;
                audPos_ += audCur_->sampleRate / kSR;
            }

            outGain_ += smoothCoef_ * (outTarget - outGain_);
            outL[i] = softClip(mixL * outGain_);
            outR[i] = softClip(mixR * outGain_);

            ppq += beatsPerSample;
            if (heldNotes_ > 0) holdClock_ += beatsPerSample;
        }
        if (padsOn_) { pads_.advance((float)ctx.numFrames / (float)kSR); setTwist(); }
        showPads();
    }

    // State beyond the parameters: the remix seed, then (2.1) the file loaded into each slot.
    //   [seed u32 LE] "LS21" then 16 x [u16 LE length][path bytes], track-major. 1.0 projects have the seed only.
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.resize(4);
        for (int b = 0; b < 4; ++b) out[(size_t)b] = (uint8_t)(seedBase_ >> (8 * b));
        out.insert(out.end(), { 'L', 'S', '2', '1' });
        std::lock_guard<std::mutex> lk(brMutex_);
        for (int t = 0; t < kTracks; ++t)
            for (int s = 0; s < kSlots; ++s)
            {
                const std::string& p = slotPath_[t][s];
                const size_t n = std::min(p.size(), (size_t)65535);
                out.push_back((uint8_t)(n & 255)); out.push_back((uint8_t)(n >> 8));
                out.insert(out.end(), p.begin(), p.begin() + (long)n);
            }
    }
    void loadExtraState(const uint8_t* data, size_t size) override
    {
        if (size < 4) return;
        uint32_t s = 0;
        for (int b = 0; b < 4; ++b) s |= (uint32_t)data[b] << (8 * b);
        pendingSeed_ = s; havePendingSeed_ = true;   // swapped in from reset() (audio side)

        std::string paths[kTracks][kSlots];
        if (size >= 8 && std::memcmp(data + 4, "LS21", 4) == 0)
        {
            size_t at = 8;
            for (int t = 0; t < kTracks; ++t)
                for (int k = 0; k < kSlots; ++k)
                {
                    if (at + 2 > size) break;
                    const size_t n = (size_t)data[at] | ((size_t)data[at + 1] << 8);
                    at += 2;
                    if (at + n > size) { at = size; break; }
                    paths[t][k].assign((const char*)data + at, n);
                    at += n;
                }
        }
        {
            std::lock_guard<std::mutex> lk(brMutex_);
            for (int t = 0; t < kTracks; ++t) for (int k = 0; k < kSlots; ++k) slotPath_[t][k] = paths[t][k];
        }
        restore_.store(true);   // the worker loads (or clears) them
    }

    // Browser lists: the value text of Place / Folder / File is the entry the knob points at.
    bool formatValue(int index, float plain, std::string& out) override
    {
        if (index >= kFirst23) return false;
        if (index >= kFirst22)
        {
            const bool bar = index >= kBarText && index < kBarText + kTracks, loop = index >= kLoopText && index < kLoopText + kTracks;
            const bool row = index >= kRowText && index < kRowText + kRows, slot = index >= kSlotText && index < kSlotText + kTracks * kSlots;
            if (bar)
            {
                const int v = viewBars_[index - kBarText].load();
                out = "Bar " + std::to_string(v / 16 + 1) + " of " + std::to_string(std::max(1, v % 16));
                return true;
            }
            if (!loop && !row && !slot && index != kPathText) return false;
            std::lock_guard<std::mutex> lk(brMutex_);
            if (loop) out = slotName(index - kLoopText, clampInt(getInt(tp(index - kLoopText, tLoop)), 0, kSlots - 1), 13);
            else if (slot) out = slotName((index - kSlotText) / kSlots, (index - kSlotText) % kSlots, 11);
            else if (row) out = rowNames_[index - kRowText];
            else out = pathName_;
            return true;
        }
        if (index != kBrPlace && index != kBrFolder && index != kBrFile) return false;
        std::lock_guard<std::mutex> lk(brMutex_);
        const std::vector<std::string>& L = index == kBrPlace ? placeNames_ : (index == kBrFolder ? folderNames_ : fileNames_);
        if (!scanned_) { out = "..."; return true; }
        const int i = pick(plain, (int)L.size());
        out = i < 0 ? (index == kBrFile ? "(no WAVs)" : "(none)") : L[(size_t)i];
        return true;
    }

private:
    struct StepPlan { bool gap = false; int slice = 0; bool rev = false; float pitch = 0.0f, gain = 1.0f; int reps = 1; };
    struct Track
    {
        Voice voice[2];
        int   cur = 0;
        Svf   svf;
        bool  filterOn = false;
        float crushHold_ = 1.0f, crushLevels = 32768.0f, crushMix = 0.0f, crushHold = 0.0f, crushCount = 0.0f;
        float tgL = 0, tgR = 0, gL = 0, gR = 0;
        float sendDelay = 0, sendVerb = 0;
        long  lastStep = -1, frozen = 0;
        StepPlan played[16];                 // what each step of the bar last played, for the picture while a cable moves the remix
        uint32_t heard = 0;                  // which of them have played
        int   ratchetLeft = 0;
        double ratchetNext = 0.0, ratchetEvery = 0.0;
        int   ratchetSlice = 0; bool ratchetRev = false; float ratchetPitch = 0.0f, ratchetGain = 1.0f;
        StepRand rnd[kVariations][kMaxSteps];
    };

    // ---- pad corners (2.3) ---------------------------------------------------------------------
    void readPads()
    {
        const bool was = padsOn_;
        padsOn_ = getBool(kPads);
        mpc::MpeSettings ms = mpe();
        if (padsOn_) ms.enabled = true;                       // one switch: the corners need per-note input
        if (ms.enabled != mpeOn_) { mpeOn_ = ms.enabled; pressure_ = 0.0f; mpeIn_.reset(); }
        mpeIn_.setSettings(ms);
        const mpc::MpePerformance pf = mpePerformance(); pressOn_ = pf.pressOn; slideOn_ = pf.slideOn;
        pads_.set(padsOn_, getInt(kPadStyle) == 1);
        if (was && !padsOn_) letGo();
        if (padsOn_) setTwist();                              // a corner's job may have been swapped
    }
    void letGo()
    {
        pads_.reset();
        for (int c = 0; c < 16; ++c) { padNotes_[c] = 0; padAge_[c] = 0; }
        setTwist();
    }
    // Works out how strongly each twist applies: from the pad struck last among those still held. True when that changed.
    bool setTwist()
    {
        lead_ = -1;
        for (int c = 0; c < 16; ++c) if (padAge_[c] > 0 && (lead_ < 0 || padAge_[c] > padAge_[lead_])) lead_ = c;
        float now[kTwists] = {};
        if (padsOn_ && lead_ >= 0)
        {
            const bool slide = getInt(kPadStyle) == 1;
            const int hit = pads_.cornerOn(lead_);
            for (int c = 0; c < 4; ++c) now[clampInt(getInt(kCorner + c), 0, kTwists - 1)] += slide ? pads_.weight(lead_, c) : (hit == c ? 1.0f : 0.0f);
        }
        bool changed = false;
        const bool frozen = twist_[xFreeze] > 0.5f;
        twisted_ = false;
        for (int x = 1; x < kTwists; ++x)
        {
            const float v = now[x] < 0.02f ? 0.0f : std::fmin(1.0f, now[x]);
            if (v != twist_[x]) { twist_[x] = v; changed = true; }
            if (v > 0.0f) twisted_ = true;
        }
        if (!frozen && twist_[xFreeze] > 0.5f) for (auto& t : tracks_) t.frozen = t.lastStep;
        return changed;
    }
    float pressNow() const { return mpeOn_ ? !pressOn_ ? 0.0f : std::max(mpeIn_.pressure(padCh_), mpeIn_.masterPressure()) : pressure_; }
    void showPads()
    {
        const int c = padsOn_ && lead_ >= 0 ? pads_.cornerOn(lead_) : -1;
        const bool on = padsOn_ && lead_ >= 0;
        padShow_.store(!padsOn_ ? 0 : c < 0 ? 1 : 2 + c, std::memory_order_relaxed);
        padAt_[0].store(on ? (int)std::lround(pads_.shownX() * 100.0f) : 0, std::memory_order_relaxed);
        padAt_[1].store(on ? (int)std::lround(pads_.shownY() * 100.0f) : 0, std::memory_order_relaxed);
        padAt_[2].store(on ? (int)std::lround(pressNow() * 100.0f) : 0, std::memory_order_relaxed);
    }

    // ---- the mod matrix (2.3) ------------------------------------------------------------------
    void readCables()
    {
        const int was = numPlugged_;
        numPlugged_ = 0; followBeat_ = remixCables_ = false;
        for (int c = 0; c < kCables; ++c)
        {
            const int from = getInt(kCable + 3 * c), to = getInt(kCable + 3 * c + 1); const float amt = get(kCable + 3 * c + 2) * 0.01f;
            if (from <= sOff || to <= dOff || std::fabs(amt) < 0.005f) continue;
            plugged_[numPlugged_++] = { from, to, amt };
            if (from == sBeat) followBeat_ = true;
            if (to >= dWild) remixCables_ = true;
        }
        if (!followBeat_) beatEnv_ = 0.0f;
        if (numPlugged_ == 0 && was > 0) { for (float& m : mod_) m = 0.0f; modRate_ = 1.0; modWait_ = 0; }
        if (!remixCables_) for (auto& t : tracks_) t.heard = 0;
    }
    float sourceNow(int s, bool running) const
    {
        switch (s)
        {
            case sLfo1: case sLfo2: { const int l = s - sLfo1; return lfo(getInt(kLfo + l * 2), kLfoBeats[clampInt(getInt(kLfo + l * 2 + 1), 0, 7)], modBeat_, 77u + (uint32_t)l * 1000u); }
            case sBar: { const double x = modBeat_ * 0.25; return running ? (float)(x - std::floor(x)) : 0.0f; }
            case sBeat: return std::fmin(1.0f, beatEnv_ * 2.4f);
            case sRandom: return hash01((int64_t)std::floor(modBeat_ * 4.0), 4242u) * 2.0f - 1.0f;
            case sPress: return pressNow();
            case sPadX: return mpeOn_ ? clamp(padsOn_ ? pads_.shownX() : mpeIn_.bend(padCh_), -1.0f, 1.0f) : 0.0f;
            case sPadY: return mpeOn_ && slideOn_ ? clamp(mpeIn_.slide(padCh_) * 2.0f - 2.0f * MpeInput::kSlideNeutral, -1.0f, 1.0f) : 0.0f;
            case sWheel: return wheel_;
            default: return 0.0f;
        }
    }
    void moveTargets(bool running)      // every kModFrames samples while a cable is plugged in
    {
        float to[kTargets] = {};
        for (int c = 0; c < numPlugged_; ++c) to[plugged_[c].to] += plugged_[c].amount * sourceNow(plugged_[c].from, running);
        for (int d = 1; d < kTargets; ++d) mod_[d] = d >= dWild ? to[d] : mod_[d] + 0.215f * (to[d] - mod_[d]);   // 3 ms, so a square LFO doesn't click
        modRate_ = mod_[dTune] == 0.0f ? 1.0 : std::exp2((double)clamp(mod_[dTune], -2.0f, 2.0f));                // full amount = an octave
    }
    float moved(float v, int target, float lo) const { return mod_[target] == 0.0f ? v : clamp(v + mod_[target], lo, 1.0f); }

    // ---- per-block controls (pow/tan once per block) -----------------------------------------
    void updateBlockControls(double bpm)
    {
        if (havePendingSeed_) { havePendingSeed_ = false; pastKept_ = 0; reseed(pendingSeed_); }
        for (int t = 0; t < kTracks; ++t)
        {
            Track& k = tracks_[t];
            const bool mute = getBool(tp(t, tMute));
            float level = mute ? 0.0f : dbToGain(get(tp(t, tLevel)));
            if (numPlugged_ > 0) level *= clamp(1.0f + mod_[dVolume], 0.0f, 2.0f) * clamp(1.0f + mod_[dLoop1 + t], 0.0f, 2.0f);
            float pl, pr;
            equalPowerPan(get(tp(t, tPan)) * 0.01f, pl, pr);
            k.tgL = level * pl; k.tgR = level * pr;

            const float f = moved(get(tp(t, tFilter)) * 0.01f, dFilter, -1.0f);   // -1 LP .. +1 HP
            k.filterOn = std::fabs(f) > 0.01f;
            if (k.filterOn)
            {
                const float a = std::fabs(f);
                if (f < 0.0f) k.svf.set(19000.0f * std::exp2(-a * 6.6f), 1.2f - 0.6f * a, false);   // 19k -> ~200 Hz
                else          k.svf.set(20.0f * std::exp2(a * 8.0f), 1.2f - 0.6f * a, true);        // 20 Hz -> ~5 kHz
            }
            const float c = moved(get(tp(t, tCrush)) * 0.01f, dCrush, 0.0f);
            k.crushMix = std::fmin(1.0f, c * 3.0f);
            k.crushHold_ = 1.0f + c * c * 24.0f;
            k.crushLevels = std::exp2(16.0f - c * 12.0f) * 0.5f;
            k.sendDelay = moved(get(tp(t, tDelay)) * 0.01f, dEcho, 0.0f);
            k.sendVerb = moved(get(tp(t, tReverb)) * 0.01f, dReverb, 0.0f);
        }
        const double beats = kDelayBeats[clampInt(getInt(kDelayTime), 0, 5)];
        delaySamples_ = clampInt((int)(beats * 60.0 / bpm * kSR), 1, (int)delayL_.size() - 1);
        delayFb_ = get(kDelayFb) * 0.01f;
        verbFb_ = 0.72f + 0.26f * get(kVerbSize) * 0.01f;
        swing_ = get(kSwing) * 0.01f;
        repitch_ = getInt(kLoopSync) == 1;
        bpm_ = bpm;
    }

    static int clampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

    // ---- step clock for one track --------------------------------------------------------
    void clockTrack(int t, double clock)
    {
        Track& k = tracks_[t];
        const int bars = kBarsValues[clampInt(getInt(tp(t, tBars)), 0, 3)];
        const int steps = 16 * bars;

        // swing delays every odd 16th
        const double stepBeats = 0.25;
        long step = (long)std::floor(clock / stepBeats);
        const double inStep = clock - (double)step * stepBeats;
        if ((step & 1) && inStep < swing_ * 0.33 * stepBeats) step -= 1;   // odd step not reached yet

        if (step != k.lastStep)
        {
            k.lastStep = step;
            triggerStep(t, (int)(((step % steps) + steps) % steps), steps);
        }

        // ratchets
        if (k.ratchetLeft > 0 && clock >= k.ratchetNext)
        {
            --k.ratchetLeft;
            k.ratchetNext += k.ratchetEvery;
            startSlice(t, k.ratchetSlice, steps, k.ratchetRev, k.ratchetPitch, k.ratchetGain);
        }
    }

    // What step s of a track plays: used by the sequencer, and by the picture of it, so the two always agree.
    StepPlan planStep(int t, int s, int steps, bool frozen = false)
    {
        StepPlan p;
        p.slice = s;
        const float density = moved(get(tp(t, tDensity)) * 0.01f, dDensity, 0.0f);
        const bool plain = variation_ == 0;
        if ((plain && !twisted_) || getBool(kKeep + t))
        {
            p.gap = get(tp(t, tDensity)) <= 0.0f;      // the untouched loop still honours Density = 0 as "silence", nothing else
            return p;
        }
        if (twist_[xFreeze] > 0.5f && !frozen)      // every step plays the one that was sounding (or the last one before it that did)
        {
            const long at = std::max(0L, tracks_[t].frozen);
            for (int back = 0; back < 16; ++back)
            {
                const StepPlan q = planStep(t, (int)(((at - back) % steps + steps) % steps), steps, true);
                if (!q.gap) return q;
            }
            p.gap = true;
            return p;
        }
        ensureVariation(variation_);
        const StepRand& r = tracks_[t].rnd[variation_][s];
        if (r.vel < twist_[xOriginal]) return p;
        const float wild = plain ? 0.0f : mod_[dWild] == 0.0f ? get(kWild) * 0.02f : clamp(get(kWild) * 0.01f + mod_[dWild], 0.0f, 1.0f) * 2.0f;
        auto amount = [&](int which, int target = dOff) { return std::fmin(1.0f, moved(get(tp(t, which)) * 0.01f, target, 0.0f) * wild); };
        if (density <= 0.0f || r.gate >= 1.0f - (1.0f - density) * wild) { p.gap = true; return p; }
        if (s % 16 != 0 && r.gate >= 1.0f - 0.65f * twist_[xThin]) { p.gap = true; return p; }      // the bar's first step always stays
        if (r.shuffle < std::fmax(amount(tShuffle, dShuffle), 0.9f * twist_[xShuffle])) p.slice = (int)(r.target * (float)steps) % steps;
        p.rev = r.rev < std::fmax(amount(tReverse, dReverse), twist_[xReverse]);
        if (r.pitch < amount(tPitch))
        {
            static const float jumps[5] = { 12.0f, -12.0f, 7.0f, -5.0f, 24.0f };
            p.pitch = jumps[(int)(r.pitchPick * 5.0f) % 5];
        }
        if (r.pitch < twist_[xOctUp]) p.pitch = 12.0f;
        if (r.pitch < twist_[xOctDown]) p.pitch = -12.0f;
        p.gain = 1.0f - amount(tDynamics) * 0.8f * r.vel;
        if (r.rep < std::fmax(amount(tRepeat, dRepeat) * 0.6f, 0.85f * twist_[xRepeat])) p.reps = 2 + (int)(r.repPick * 3.0f);   // 2..4
        return p;
    }

    // The slice view (audio thread, about 20 times a second): the bar each track is on, as numbers the pictures follow.
    void drawView()
    {
        bool playing = false;
        for (int t = 0; t < kTracks; ++t)
        {
            const Track& k = tracks_[t];
            const int bars = kBarsValues[clampInt(getInt(tp(t, tBars)), 0, 3)], steps = 16 * bars;
            if (k.lastStep >= 0)
            {
                playing = true;
                viewBar_[t] = (int)((k.lastStep / 16) % bars);
                viewStep_.store(1 + (int)(k.lastStep % 16));
            }
            if (viewBar_[t] >= bars) viewBar_[t] = 0;
            viewBars_[t].store(viewBar_[t] * 16 + bars);
            const Loop& loop = *cur_[t][clampInt(getInt(tp(t, tLoop)), 0, kSlots - 1)];
            for (int s = 0; s < 16; ++s)
            {
                // a cable changes the remix from moment to moment, so then the picture shows what each step last played
                const StepPlan p = remixCables_ && (k.heard >> s & 1) ? k.played[s] : planStep(t, viewBar_[t] * 16 + s, steps);
                int colour = 0, shape = 0;
                if (!p.gap && loop.frames() >= 64)
                {
                    colour = 1 + (p.slice % 16) * 3 + (p.pitch > 0.0f ? 1 : (p.pitch < 0.0f ? 2 : 0));
                    const int n = Loop::kPeaks / steps, at = p.slice * n;
                    int top = 0, early = 0, late = 0;
                    for (int i = 0; i < n; ++i)
                    {
                        const int v = loop.peaks[at + i];
                        top = std::max(top, v);
                        (i < n / 2 ? early : late) += v;
                    }
                    const float loud = std::sqrt((float)top / 255.0f * p.gain);
                    const int level = loud < 0.12f ? 0 : clampInt(1 + (int)(loud * 4.0f), 1, 4);
                    const int held = late * 2 > early ? 1 : 0;
                    shape = 1 + (((level * 2 + held) * 2 + (p.rev ? 1 : 0)) * 4 + p.reps - 1);
                }
                viewColour_[t * 16 + s].store((uint8_t)colour, std::memory_order_relaxed);
                viewShape_[t * 16 + s].store((uint8_t)shape, std::memory_order_relaxed);
            }
        }
        if (!playing) viewStep_.store(0);
    }

    // Tells the MPC's screen about values the plugin changed itself. Telling it can wait on the screen, so this has its own
    // thread: never the audio thread, and never while holding a lock. Only what changed is sent; pictures that change often
    // cost the MPC's screen thread time, so the slices are sent at most 7 times a second.
    void screenLoop()
    {
        std::string shown[kFirst23 - kFirst22];
        int tick = 0;
        while (!quit_.load())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            if (blockCount_.load() == 0) continue;      // the MPC is still loading us
            auto show = [this](int index, int value)
            {
                if (getInt(index) != value) setFromWorker(index, param(index).toNormalised((float)value));
            };
            show(kPlayhead, viewStep_.load());
            show(kPadShow, padShow_.load(std::memory_order_relaxed));
            for (int a = 0; a < 3; ++a) show(kPadX + a, padAt_[a].load(std::memory_order_relaxed));
            if (pickedVariation_.exchange(false)) notifyHostParameterChanged(kVariation);
            if (++tick % 5) continue;
            for (int c = 0; c < kCells && !quit_.load(); ++c)
            {
                show(kColour + c, viewColour_[c].load(std::memory_order_relaxed));
                show(kShape + c, viewShape_[c].load(std::memory_order_relaxed));
            }
            // a line of text: its value steps along each time the words change, so the MPC sees a new value and reads them again
            auto say = [&](int index)
            {
                std::string now;
                formatValue(index, 0.0f, now);
                std::string& was = shown[index - kFirst22];
                if (now == was) return;
                was = now;
                const float v = getNormalised(index) + 0.0625f;
                setFromWorker(index, v > 0.95f ? 0.0625f : v);
            };
            for (int t = 0; t < kTracks; ++t) { say(kBarText + t); say(kLoopText + t); }
            for (int r = 0; r < kRows; ++r) say(kRowText + r);
            for (int k = 0; k < kTracks * kSlots; ++k) say(kSlotText + k);
            say(kPathText);
        }
    }

    // The name on a slot's tile: the file loaded into it, or the built-in loop. Call with brMutex_ held.
    std::string slotName(int t, int k, size_t most) const
    {
        static const char* const own[kTracks] = { "Drums ", "Bass ", "Chords ", "Perc " };
        const std::string& p = slotPath_[t][k];
        if (p.empty()) return base_[t][k].user ? "My loop " + std::to_string(k + 1) : own[t] + std::to_string(k + 1);
        const size_t cut = p.find_last_of("/\\");
        return shortName(cut == std::string::npos ? p : p.substr(cut + 1), true, most);
    }

    void triggerStep(int t, int s, int steps)
    {
        Track& k = tracks_[t];
        k.ratchetLeft = 0;
        const Loop& loop = *cur_[t][clampInt(getInt(tp(t, tLoop)), 0, kSlots - 1)];
        if (loop.frames() < 64) return;

        const StepPlan p = planStep(t, s, steps);
        if (remixCables_) { k.played[s % 16] = p; k.heard |= 1u << (s % 16); }
        if (p.gap) { for (auto& v : k.voice) if (v.active) cut(v); return; }

        startSlice(t, p.slice, steps, p.rev, p.pitch, p.gain);
        if (p.reps > 1)
        {
            k.ratchetLeft = p.reps - 1;
            k.ratchetEvery = 0.25 / p.reps;
            k.ratchetNext = (double)k.lastStep * 0.25 + k.ratchetEvery;   // beats, same clock as clockTrack()
            k.ratchetSlice = p.slice; k.ratchetRev = p.rev; k.ratchetPitch = p.pitch; k.ratchetGain = p.gain * 0.85f;
        }
    }

    void startSlice(int t, int slice, int steps, bool rev, float pitchSt, float gain)
    {
        Track& k = tracks_[t];
        const Loop& loop = *cur_[t][clampInt(getInt(tp(t, tLoop)), 0, kSlots - 1)];
        const double len = (double)loop.frames();
        const double sliceLen = len / steps;

        double rate = loop.sampleRate / kSR;
        if (repitch_)
        {
            // stretch by repitching so one slice lasts exactly one 16th at the MPC tempo
            const double stepSamples = 0.25 * 60.0 / bpm_ * kSR;
            rate = sliceLen / stepSamples;
        }
        rate *= std::pow(2.0, (double)(pitchSt + get(tp(t, tTune))) / 12.0);

        // old voice -> release, new voice in the other slot
        Voice& old = k.voice[k.cur];
        if (old.active) cut(old);
        k.cur ^= 1;
        Voice& v = k.voice[k.cur];
        v.active = true;
        v.lo = slice * sliceLen;
        v.hi = std::fmin(len - 1.0, v.lo + sliceLen);
        v.rate = rev ? -rate : rate;
        v.pos = rev ? v.hi - 1.0 : v.lo;
        v.gain = gain;
        v.env = 0.0f;
        v.release = 1.0f;
        v.releasing = false;
    }

    inline void cut(Voice& v) { if (v.active) v.releasing = true; }

    inline float renderVoices(Track& k)
    {
        const Loop& loop = loopFor(k);
        const int frames = loop.frames();
        if (frames < 2) return 0.0f;
        float out = 0.0f;
        const float step = 1.0f / fadeSamples_;
        for (auto& v : k.voice)
        {
            if (!v.active) continue;
            // interpolate
            int i0 = (int)v.pos;
            if (i0 < 0) i0 = 0;
            if (i0 >= frames - 1) i0 = frames - 2;
            const float fr = (float)(v.pos - i0);
            const float s = loop.at(i0) + (loop.at(i0 + 1) - loop.at(i0)) * fr;

            // envelope: attack, end-of-slice fade, release on cut
            if (v.env < 1.0f) v.env = std::fmin(1.0f, v.env + step);
            const double remain = (v.rate > 0.0 ? (v.hi - v.pos) : (v.pos - v.lo)) / std::fabs(v.rate * modRate_);
            float endFade = remain < fadeSamples_ ? (float)remain * step : 1.0f;
            if (v.releasing) { v.release -= step; if (v.release <= 0.0f) { v.active = false; continue; } }
            out += s * v.gain * v.env * endFade * v.release;

            v.pos += v.rate * modRate_;
            if (v.pos >= v.hi || v.pos < v.lo) v.active = false;
        }
        return out;
    }

    const Loop& loopFor(const Track& k) const
    {
        const int t = (int)(&k - &tracks_[0]);
        return *cur_[t][clampInt(getInt(tp(t, tLoop)), 0, kSlots - 1)];
    }

    // ---- variations ------------------------------------------------------------------------
    // Re-rolling is lazy: a variation's table is rebuilt the first time it is used after a
    // reseed, so flipping Remix costs almost nothing on the audio thread.
    void reseed(uint32_t base)
    {
        seedBase_ = base;
        for (int v = 0; v < kVariations; ++v) dirty_[v] = true;
    }
    void newRemixes()
    {
        past_[pastCount_++ % kPast] = seedBase_;
        pastKept_ = std::min(pastKept_ + 1, kPast);
        reseed(seedBase_ * 2654435761u + 12345u);
    }
    // Chosen by the plugin or by a pad: the lit tile follows.
    void pickVariation(int v)
    {
        if (v == variation_ && v == lastVariationParam_) return;
        variation_ = lastVariationParam_ = v;
        setNormalised(kVariation, param(kVariation).toNormalised((float)v));
        pickedVariation_.store(true);
    }
    void ensureVariation(int v)
    {
        if (!dirty_[v]) return;
        dirty_[v] = false;
        for (int t = 0; t < kTracks; ++t)
        {
            Rng r(seedBase_ ^ (uint32_t)(t * 0x9E37 + v * 0x85EB + 1));
            for (int s = 0; s < kMaxSteps; ++s) roll(tracks_[t].rnd[v][s], r);
        }
    }
    static void roll(StepRand& x, Rng& r)
    {
        x.shuffle = r.uni(); x.target = r.uni(); x.rev = r.uni(); x.gate = r.uni();
        x.pitch = r.uni(); x.pitchPick = r.uni(); x.vel = r.uni(); x.rep = r.uni(); x.repPick = r.uni();
        x.gate = x.gate * 0.98f + 0.02f;   // keeps Density 100% fully dense
    }
    void evolve()
    {
        const float amt = get(kEvolve) * 0.01f;
        if (amt <= 0.0f || variation_ == 0) return;
        ensureVariation(variation_);
        Rng r(evolveSeed_ = evolveSeed_ * 1664525u + 1013904223u);
        for (int t = 0; t < kTracks; ++t)
            for (int s = 0; s < kMaxSteps; ++s)
                if (r.uni() < amt * 0.25f) roll(tracks_[t].rnd[variation_][s], r);
    }

    // ---- loops -----------------------------------------------------------------------------
    void loadLoops()
    {
        for (int t = 0; t < kTracks; ++t)
            for (int s = 0; s < kSlots; ++s)
            {
                Loop& L = base_[t][s];
                const std::string rel = "Loops/Track" + std::to_string(t + 1) + "/" + std::to_string(s + 1) + ".wav";
                dsp::WavData w;
                if (dsp::loadWav(mpc::contentPath(rel), w) && !w.channels.empty())
                {
                    const size_t frames = std::min(w.channels[0].size(), (size_t)(w.sampleRate * kMaxLoopSecs));
                    L.data.resize(frames);
                    const float inv = 1.0f / (float)w.channels.size();
                    for (size_t i = 0; i < frames; ++i)
                    {
                        float m = 0.0f;
                        for (auto& ch : w.channels) m += ch[i];
                        L.data[i] = (int16_t)std::lrint(clamp(m * inv, -1.0f, 1.0f) * 32767.0f);
                    }
                    L.sampleRate = w.sampleRate;
                    L.user = true;
                    L.measure();
                    mpc::log(("LoopShifter: loaded " + rel).c_str());
                }
                else
                {
                    LoopSynth::make(t, s, L);
                }
            }
    }

    void addPrograms()
    {
        // Programs set only what they name; build from the defaults so the order stays right.
        auto base = [this]() {
            std::vector<float> v((size_t)kFirst23);           // stops before the pads and cables, so a program never switches them
            for (int i = 0; i < kFirst23; ++i) v[(size_t)i] = param(i).def;
            return v;
        };
        auto setT = [](std::vector<float>& v, int t, int p, float x) { v[(size_t)tp(t, p)] = x; };

        addProgram("Fresh Remix", base());

        auto v = base();            // Glitch Hop: heavy shuffle + ratchets on drums and perc
        v[kVariation] = 3; v[kEvolve] = 30;
        for (int t = 0; t < kTracks; ++t) { setT(v, t, tShuffle, 55); setT(v, t, tRepeat, t == 1 ? 10 : 45); setT(v, t, tReverse, 25); }
        setT(v, 3, tCrush, 35);
        addProgram("Glitch Hop", v);

        v = base();                 // Ambient Drift: reverse + pitch, lots of space, sparse
        v[kVariation] = 5; v[kEvolve] = 60; v[kVerbSize] = 95; v[kDelayFb] = 60;
        setT(v, 0, tDensity, 45); setT(v, 0, tFilter, -55);
        for (int t = 0; t < kTracks; ++t) { setT(v, t, tReverse, 50); setT(v, t, tPitch, 25); setT(v, t, tReverb, 60); setT(v, t, tDelay, 40); }
        setT(v, 2, tLoop, 0);
        addProgram("Ambient Drift", v);

        v = base();                 // Lo-Fi Chop: swing, crush, LP filter
        v[kVariation] = 7; v[kSwing] = 55;
        for (int t = 0; t < kTracks; ++t) { setT(v, t, tCrush, 30); setT(v, t, tFilter, -30); setT(v, t, tShuffle, 30); }
        setT(v, 0, tLoop, 1); setT(v, 1, tLoop, 1); setT(v, 2, tLoop, 1); setT(v, 3, tLoop, 0);
        addProgram("Lo-Fi Chop", v);

        v = base();                 // Straight Loops: the untouched loops
        v[kVariation] = 0;
        addProgram("Straight Loops", v);
    }


    // ---- file browser (worker thread) ------------------------------------------------------
    // Polls the BROWSE parameters every 15 ms. It owns the BrowserModel and every loop it loads;
    // the audio thread only ever sees finished loops through slotPath_/audPtr_ pointer swaps.
    static int pick(float norm, int n)
    {
        if (n <= 0) return -1;
        const int i = (int)(norm * (float)n);
        return i < 0 ? 0 : (i >= n ? n - 1 : i);
    }
    static float normFor(int i, int n) { return n <= 0 ? 0.0f : ((float)i + 0.5f) / (float)n; }

    static std::string shortName(const std::string& file, bool stripExt, size_t most = 22)
    {
        std::string n = file;
        if (stripExt && n.size() > 4)
        {
            std::string e = n.substr(n.size() - 4);
            for (char& c : e) c = (char)std::tolower((unsigned char)c);
            if (e == ".wav") n.resize(n.size() - 4);
        }
        if (n.size() > most)
        {
            n.resize(most - 1);
            while (!n.empty() && ((unsigned char)n.back() & 0xC0) == 0x80) n.pop_back();   // never half of an accented letter
            if (!n.empty() && ((unsigned char)n.back() & 0x80)) n.pop_back();
            n += "~";
        }
        return n;
    }

    // Reads a WAV into a mono 16-bit loop. Returns nullptr when it cannot (missing, not a WAV, too big).
    static Loop* readLoop(const std::string& path, double maxSecs)
    {
        std::error_code ec;
        const auto bytes = echoscape::fs::file_size(echoscape::fs::u8path(path), ec);
        if (ec || bytes > 80u * 1024u * 1024u) return nullptr;   // keep memory sane on the MPC
        dsp::WavData w;
        if (!dsp::loadWav(path, w) || w.channels.empty() || w.channels[0].size() < 64) return nullptr;
        Loop* L = new Loop();
        const size_t frames = std::min(w.channels[0].size(), (size_t)(w.sampleRate * maxSecs));
        L->data.resize(frames);
        const float inv = 1.0f / (float)w.channels.size();
        for (size_t i = 0; i < frames; ++i)
        {
            float m = 0.0f;
            for (auto& ch : w.channels) m += ch[i];
            L->data[i] = (int16_t)std::lrint(clamp(m * inv, -1.0f, 1.0f) * 32767.0f);
        }
        L->sampleRate = w.sampleRate > 0 ? w.sampleRate : kSR;
        L->user = true;
        L->measure();
        return L;
    }

    // Publish `next` (or `fallback` when null), then free what was there once no block can still use it.
    void swapLoop(std::atomic<const Loop*>& slot, Loop*& owned, Loop* next, const Loop* fallback)
    {
        Loop* old = owned;
        owned = next;
        slot.store(next ? next : fallback, std::memory_order_release);
        if (!old) return;
        const uint32_t c0 = blockCount_.load();
        for (int i = 0; i < 200 && inProcess_.load() && blockCount_.load() == c0; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        delete old;
    }

    void setFromWorker(int index, float norm)
    {
        setNormalised(index, norm);
        notifyHostParameterChanged(index);   // the MPC redraws the control and re-reads its value text
    }

    void workerMain()
    {
        // a file-system surprise (odd file names, a drive pulled mid-scan) must never take the host down
        for (int attempt = 0; attempt < 5 && !quit_.load(); ++attempt)
        {
            try { workerLoop(); return; }
            catch (...) { mpc::log("LoopShifter: browser error, restarting it"); std::this_thread::sleep_for(std::chrono::milliseconds(200)); }
        }
    }

    void workerLoop()
    {
        namespace fs = echoscape::fs;
        using echoscape::BrowserModel;
        using echoscape::BrowserEntry;

        // ---- places -----------------------------------------------------------------------
        BrowserModel bm;
        std::vector<fs::path> bases { "/media", "/run/media", "/Volumes" };
        bool home = true;
        if (const char* e = std::getenv("ECHOSCAPE_LS_ROOTS"))   // tests: a ':'-separated list of folders whose sub-folders are drives
        {
            bases.clear(); home = false;
            std::string cur;
            for (const char* c = e; ; ++c)
            {
                if (*c == ':' || *c == 0) { if (!cur.empty()) bases.push_back(fs::u8path(cur)); cur.clear(); if (!*c) break; }
                else cur += *c;
            }
        }
        std::error_code ec;
        if (fs::exists("/media/az01-internal", ec)) home = false;   // on an MPC: drives only
        bm.configureDrives(bases, {}, home);
        const fs::path placesFile = fs::u8path(mpc::pluginFolder()) / "Loop Shifter Places.txt";
        bm.loadPlaces(placesFile);

        struct Place { std::string label; fs::path path; int kind; };   // kind 0 Favourites, 1 Recent, 2 folder
        std::vector<Place> places;
        auto buildPlaces = [&]()
        {
            places.clear();
            places.push_back({ "Favourites", {}, 0 });
            places.push_back({ "Recent", {}, 1 });
            const fs::path own = fs::u8path(mpc::contentPath("Loops"));
            if (fs::is_directory(own, ec)) places.push_back({ "Plugin Loops", own, 2 });
            for (auto& d : bm.drives()) places.push_back({ d.label, d.path, 2 });
        };
        buildPlaces();

        // ---- current view -------------------------------------------------------------------
        int placeIdx = -1, mode = 2;
        fs::path root;                                     // the place's top folder (Folder can't go above it)
        std::vector<BrowserEntry> folders, files;          // folders[0] may be the "up" entry
        bool hasUp = false;
        // the LOAD page's list: the places, or the folders then the files of the current view
        bool atPlaces = true;
        bool pageUsed = false;                             // a line was tapped: Audition then needs a chosen file
        int first = 0, chosen = -1;                        // the top line, and the chosen file (-1 = none yet)

        auto publish = [&]()
        {
            std::vector<std::string> pn, fn, fi;
            for (auto& p : places) pn.push_back(shortName(p.label, false));
            for (size_t i = 0; i < folders.size(); ++i)
                fn.push_back((hasUp && i == 0) ? "< " + shortName(folders[i].name, false) : shortName(folders[i].name, false) + "/");
            for (auto& f : files) fi.push_back(shortName(f.name, true));
            std::lock_guard<std::mutex> lk(brMutex_);
            placeNames_.swap(pn); folderNames_.swap(fn); fileNames_.swap(fi);
            scanned_ = true;
        };
        auto list = [&]()
        {
            folders.clear(); files.clear(); hasUp = false;
            const size_t kCap = 2000;
            if (mode == 0)
            {
                for (auto& e : BrowserModel::entriesFor(bm.favourites())) if (e.isFolder && folders.size() < kCap) folders.push_back(e);
            }
            else if (mode == 1)
            {
                for (auto& e : BrowserModel::entriesFor(bm.recents())) if (!e.isFolder && files.size() < kCap) files.push_back(e);
            }
            else
            {
                const fs::path cur = bm.currentDir();
                if (!cur.empty() && cur.lexically_normal() != root.lexically_normal() && BrowserModel::isUnder(cur, root))
                {
                    BrowserEntry up; up.path = cur.parent_path(); up.name = cur.filename().string(); up.isFolder = true;
                    folders.push_back(up); hasUp = true;
                }
                for (auto& e : bm.entries())
                {
                    if (e.isFolder) { if (folders.size() < kCap) folders.push_back(e); }
                    else if (files.size() < kCap) files.push_back(e);
                }
            }
            publish();
            setFromWorker(kBrFolder, normFor(0, (int)folders.size()));
            setFromWorker(kBrFile, normFor(0, (int)files.size()));
            first = 0; atPlaces = false; chosen = -1;
        };
        auto goPlace = [&](int i)
        {
            placeIdx = i;
            if (i < 0 || i >= (int)places.size()) { mode = 1; list(); return; }
            mode = places[(size_t)i].kind;
            if (mode == 2) { root = places[(size_t)i].path; bm.open(root); }
            list();
        };
        auto openFolder = [&](const fs::path& p)
        {
            if (mode != 2)
            {
                // from Favourites: browse inside the drive that holds it (so Up works), else the folder itself
                root = p;
                for (auto& d : bm.drives()) if (BrowserModel::isUnder(p, d.path)) { root = d.path; break; }
                mode = 2;
            }
            bm.open(p);
            list();
        };
        auto savePlaces = [&]() { bm.savePlaces(placesFile); };

        auto loadInto = [&](int t, int k, const std::string& path) -> bool
        {
            Loop* L = readLoop(path, kMaxLoopSecs);
            if (!L) { mpc::log("LoopShifter: could not load %s", path.c_str()); return false; }
            const double secs = (double)L->frames() / L->sampleRate;
            swapLoop(slotPtr_[t][k], owned_[t][k], L, &base_[t][k]);
            { std::lock_guard<std::mutex> lk(brMutex_); slotPath_[t][k] = path; }
            // play what was just loaded: point the track at the slot, and size Bars to the file
            setFromWorker(tp(t, tLoop), param(tp(t, tLoop)).toNormalised((float)k));
            if (getBool(kBrAutoBars))
            {
                const double bars = secs * (double)bpmOut_.load() / 240.0;
                if (bars > 0.35 && bars < 12.0)
                {
                    int best = 0; double bestD = 1e9;
                    for (int b = 0; b < 4; ++b) { const double d = std::fabs(std::log2(bars / kBarsValues[b])); if (d < bestD) { bestD = d; best = b; } }
                    setFromWorker(tp(t, tBars), param(tp(t, tBars)).toNormalised((float)best));
                }
            }
            mpc::log("LoopShifter: loaded %s into T%d slot %d", path.c_str(), t + 1, k + 1);
            return true;
        };

        // ---- the LOAD page ---------------------------------------------------------------------
        const int kBuiltIn = -2;                            // chosen: "put the built-in loop back"
        auto openCount = [&]() { return (int)folders.size() - (hasUp ? 1 : 0); };     // the "up" entry has its own button
        auto listCount = [&]() { return atPlaces ? (int)places.size() + 1 : openCount() + (int)files.size(); };
        std::string note;                                  // said in place of the path until something else is tapped
        auto showList = [&]()
        {
            const int n = listCount();
            first = std::max(0, std::min(first, n - 1));
            std::string names[kRows], path;
            int kinds[kRows] = {};
            bool starred = false;
            for (int r = 0; r < kRows; ++r)
            {
                const int i = first + r;
                if (i >= n) continue;
                if (atPlaces && i == n - 1) { names[r] = "Built-in loop"; kinds[r] = chosen == kBuiltIn ? rChosen : rFile; }
                else if (atPlaces) { names[r] = shortName(places[(size_t)i].label, false, 28); kinds[r] = rFolder; }
                else if (i < openCount()) { names[r] = shortName(folders[(size_t)(i + (hasUp ? 1 : 0))].name, false, 28); kinds[r] = rFolder; }
                else { const int f = i - openCount(); names[r] = shortName(files[(size_t)f].name, true, 28); kinds[r] = f == chosen ? rChosen : rFile; }
            }
            if (atPlaces) path = "Where are your loops?";
            else if (mode != 2) path = mode == 0 ? "Favourites" : "Recent";
            else path = bm.currentDir().filename().u8string();
            if (mode == 2 && !atPlaces) for (auto& f : bm.favourites()) starred = starred || f == bm.currentDir();
            if (!atPlaces && n == 0) names[0] = mode == 0 ? "No starred folders yet" : (mode == 1 ? "Nothing loaded yet" : "No WAV files here");
            {
                std::lock_guard<std::mutex> lk(brMutex_);
                for (int r = 0; r < kRows; ++r) rowNames_[r] = names[r];
                pathName_ = note.empty() ? shortName(path, false, 28) : note;
            }
            for (int r = 0; r < kRows; ++r)
                if (getInt(kRowIcon + r) != kinds[r]) setFromWorker(kRowIcon + r, param(kRowIcon + r).toNormalised((float)kinds[r]));
            if (getBool(kStarOn) != starred) setFromWorker(kStarOn, starred ? 1.0f : 0.0f);
        };

        publish();
        goPlace(pick(getNormalised(kBrPlace), (int)places.size()));
        atPlaces = true;
        int lastFile = pick(getNormalised(kBrFile), (int)files.size());

        // ---- edge detection ------------------------------------------------------------------
        bool lastOpen = getBool(kBrOpen), lastFav = getBool(kBrFav), lastPrev = getBool(kBrPrev),
             lastNext = getBool(kBrNext), lastLoad = getBool(kBrLoad);
        std::string auditioned;
        int driveCheck = 0;

        while (!quit_.load(std::memory_order_acquire))
        {
            // drives come and go (USB sticks, SD cards): check about every 2 s
            if (++driveCheck >= 130)
            {
                driveCheck = 0;
                const size_t before = bm.drives().size();
                bm.refreshDrives();
                if (bm.drives().size() != before)
                {
                    buildPlaces();
                    publish();
                    setFromWorker(kBrPlace, normFor(std::min(placeIdx, (int)places.size() - 1), (int)places.size()));
                }
            }

            const int pIdx = pick(getNormalised(kBrPlace), (int)places.size());
            if (pIdx != placeIdx) goPlace(pIdx);

            const bool open = getBool(kBrOpen);
            if (open != lastOpen)
            {
                lastOpen = open;
                const int f = pick(getNormalised(kBrFolder), (int)folders.size());
                if (f >= 0) openFolder(folders[(size_t)f].path);   // the "<" entry's path is the parent
            }

            const bool fav = getBool(kBrFav);
            if (fav != lastFav)
            {
                lastFav = fav;
                fs::path target;
                if (mode == 2) target = bm.currentDir();
                else if (mode == 0) { const int f = pick(getNormalised(kBrFolder), (int)folders.size()); if (f >= 0) target = folders[(size_t)f].path; }
                if (!target.empty()) { bm.toggleFavourite(target); savePlaces(); if (mode == 0) list(); }
            }

            const bool prev = getBool(kBrPrev), next = getBool(kBrNext);
            if ((prev != lastPrev || next != lastNext) && !files.empty())
            {
                const int n = (int)files.size();
                int i = pick(getNormalised(kBrFile), n);
                if (prev != lastPrev) i = (i - 1 + n) % n;
                if (next != lastNext) i = (i + 1) % n;
                setFromWorker(kBrFile, normFor(i, n));
            }
            lastPrev = prev; lastNext = next;

            // audition follows the highlighted file
            {
                std::string want;
                if (getBool(kBrAudition) && (!pageUsed || (chosen >= 0 && !atPlaces))) { const int i = pick(getNormalised(kBrFile), (int)files.size()); if (i >= 0) want = files[(size_t)i].path.u8string(); }
                if (want != auditioned)
                {
                    auditioned = want;
                    swapLoop(audPtr_, audOwned_, want.empty() ? nullptr : readLoop(want, 30.0), nullptr);
                }
            }

            const bool load = getBool(kBrLoad);
            if (load != lastLoad)
            {
                lastLoad = load;
                const int i = pick(getNormalised(kBrFile), (int)files.size());
                if (i >= 0)
                {
                    const std::string path = files[(size_t)i].path.u8string();
                    const int t = clampInt(getInt(kBrTarget), 0, kTracks - 1), k = clampInt(getInt(kBrSlot), 0, kSlots - 1);
                    if (loadInto(t, k, path))
                    {
                        bm.pushRecent(files[(size_t)i].path);
                        savePlaces();
                        if (mode == 1) list();
                    }
                }
            }

            // ---- the LOAD page's buttons ----
            for (int r = 0; r < kRows; ++r)
            {
                if (!takeTap(kRowTap + r)) continue;
                const int i = first + r;
                if (i >= listCount()) continue;
                note.clear();
                pageUsed = true;
                if (atPlaces && i == (int)places.size()) chosen = kBuiltIn;
                else if (atPlaces) { setFromWorker(kBrPlace, normFor(i, (int)places.size())); goPlace(i); lastFile = pick(getNormalised(kBrFile), (int)files.size()); }
                else if (i < openCount()) { const fs::path to = folders[(size_t)(i + (hasUp ? 1 : 0))].path; openFolder(to); lastFile = pick(getNormalised(kBrFile), (int)files.size()); }
                else { chosen = i - openCount(); setFromWorker(kBrFile, normFor(chosen, (int)files.size())); lastFile = chosen; }
            }
            if (takeTap(kListUp))
            {
                note.clear();
                if (!atPlaces && hasUp) { const fs::path to = folders[0].path; openFolder(to); lastFile = pick(getNormalised(kBrFile), (int)files.size()); }
                else { atPlaces = true; first = 0; chosen = -1; }
            }
            if (takeTap(kListBack)) first = std::max(0, first - kRows);
            if (takeTap(kListMore) && first + kRows < listCount()) first += kRows;
            if (takeTap(kStarTap) && mode == 2 && !atPlaces && !bm.currentDir().empty()) { bm.toggleFavourite(bm.currentDir()); savePlaces(); }
            // the File knob moves the highlight, and the list follows it
            {
                const int f = pick(getNormalised(kBrFile), (int)files.size());
                if (f != lastFile && !atPlaces && f >= 0)
                {
                    lastFile = chosen = f;
                    note.clear();
                    const int line = openCount() + f;
                    if (line < first || line >= first + kRows) first = line / kRows * kRows;
                }
            }
            for (int q = 0; q < kTracks * kSlots; ++q)
            {
                if (!takeTap(kSlotTap + q)) continue;
                const int t = q / kSlots, k = q % kSlots;
                const std::string where = "Loop " + std::to_string(t + 1) + ", slot " + std::to_string(k + 1);
                if (chosen == kBuiltIn)
                {
                    swapLoop(slotPtr_[t][k], owned_[t][k], nullptr, &base_[t][k]);
                    { std::lock_guard<std::mutex> lk(brMutex_); slotPath_[t][k].clear(); }
                    setFromWorker(tp(t, tLoop), param(tp(t, tLoop)).toNormalised((float)k));
                    if (getBool(kBrAutoBars) && !base_[t][k].user) setFromWorker(tp(t, tBars), 0.0f);      // they are one bar long
                    note = "Built-in: " + where;
                }
                else if (chosen >= 0 && chosen < (int)files.size())
                {
                    const fs::path file = files[(size_t)chosen].path;
                    const bool ok = loadInto(t, k, file.u8string());
                    note = ok ? "Loaded: " + where : "That file won't load";
                    if (ok) { bm.pushRecent(file); savePlaces(); }
                }
                else note = "Pick a loop first";
            }
            showList();

            // project / preset restore: load the saved files, or go back to the built-in loops
            if (restore_.exchange(false))
            {
                std::string want[kTracks][kSlots];
                { std::lock_guard<std::mutex> lk(brMutex_); for (int t = 0; t < kTracks; ++t) for (int k = 0; k < kSlots; ++k) want[t][k] = slotPath_[t][k]; }
                for (int t = 0; t < kTracks; ++t)
                    for (int k = 0; k < kSlots; ++k)
                    {
                        Loop* L = want[t][k].empty() ? nullptr : readLoop(want[t][k], kMaxLoopSecs);
                        if (!want[t][k].empty() && !L) mpc::log("LoopShifter: saved loop missing: %s", want[t][k].c_str());
                        swapLoop(slotPtr_[t][k], owned_[t][k], L, &base_[t][k]);
                    }
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
    }

    // ---- state -------------------------------------------------------------------------------
    static constexpr char kUid[5] = "ENeb";

    Loop  base_[kTracks][kSlots];                       // built-in (or Content/Loops) loops, never freed
    std::atomic<const Loop*> slotPtr_[kTracks][kSlots];  // what each slot plays (worker writes)
    const Loop* cur_[kTracks][kSlots] = {};              // audio thread's copy for this block
    Loop* owned_[kTracks][kSlots] = {};                  // worker: browser-loaded loops it owns
    std::atomic<const Loop*> audPtr_ { nullptr };
    const Loop* audCur_ = nullptr;
    Loop* audOwned_ = nullptr;
    double audPos_ = 0.0;
    float  audEnv_ = 0.0f;
    std::atomic<bool> inProcess_ { false };
    std::atomic<uint32_t> blockCount_ { 0 };
    std::atomic<float> bpmOut_ { 120.0f };
    std::mutex brMutex_;                                  // guards the lists below and slotPath_ (never taken on the audio thread)
    std::vector<std::string> placeNames_, folderNames_, fileNames_;
    bool scanned_ = false;
    std::string slotPath_[kTracks][kSlots];
    std::atomic<bool> restore_ { false }, quit_ { false };
    std::thread worker_, screen_;

    // ---- 2.3 pads and cables (audio thread, but for the four values the screen follows)
    MpeInput mpeIn_;
    MpcePads pads_;
    bool  padsOn_ = false, mpeOn_ = false, pressOn_ = true, slideOn_ = true, twisted_ = false, followBeat_ = false, remixCables_ = false;
    int   padCh_ = 0, lead_ = -1, padNotes_[16] = {}, numPlugged_ = 0, modWait_ = 0;
    uint32_t padAge_[16] = {}, padCount_ = 0;
    float twist_[kTwists] = {}, mod_[kTargets] = {}, pressure_ = 0.0f, wheel_ = 0.0f, beatEnv_ = 0.0f;
    double modBeat_ = 0.0, modRate_ = 1.0;
    struct Cable { int from, to; float amount; } plugged_[kCables] = {};
    std::atomic<int> padShow_ { 0 }, padAt_[3] = {};

    // ---- 2.2 pages
    std::string rowNames_[kRows], pathName_;              // guarded by brMutex_
    std::atomic<int64_t> lastTouch_[kFirst23 - kFirst22] = {};
    std::atomic<bool> wasOn_[kFirst23 - kFirst22] = {}, tapped_[kFirst23 - kFirst22] = {};
    std::atomic<uint8_t> viewColour_[kCells] = {}, viewShape_[kCells] = {};
    std::atomic<int> viewStep_ { 0 }, viewBars_[kTracks] = {};   // viewBars_: bar * 16 + bars
    std::atomic<bool> pickedVariation_ { false };
    int viewBar_[kTracks] = {}, viewWait_ = 0;            // audio thread
    static constexpr int kPast = 32;
    uint32_t past_[kPast] = {};                           // earlier remix seeds, for LAST REMIXES (audio thread)
    uint32_t pastCount_ = 0;
    int pastKept_ = 0;
    Track tracks_[kTracks];

    std::vector<float> delayL_, delayR_;
    int   delayW_ = 0, delaySamples_ = 11025;
    float delayFb_ = 0.4f, delayDamp_ = 0.0f;
    Comb  combL_[4], combR_[4];
    Allpass apL_[2], apR_[2];
    float verbFb_ = 0.8f;
    int   verbTail_ = 0;

    float fadeSamples_ = 110.0f, smoothCoef_ = 0.01f, outGain_ = 1.0f;
    double swing_ = 0.0, bpm_ = 120.0;
    bool  repitch_ = false;

    int   variation_ = 1, lastVariationParam_ = 1;
    bool  lastRemix_ = false;
    uint32_t seedBase_ = 0x5EED, evolveSeed_ = 1, pendingSeed_ = 0;
    bool  havePendingSeed_ = false;
    bool  dirty_[kVariations] = {};
    int   heldNotes_ = 0;
    double holdClock_ = 0.0;
    long  lastCycle_ = -1;
};

MPC_PLUGIN_ENTRY(LoopShifter)
