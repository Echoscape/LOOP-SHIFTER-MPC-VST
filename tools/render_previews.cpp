// Renders the audio previews in previews/audio/ with the real SliceTrack
// engine, so the demos are exactly what the plugin's DSP does.
//
//   g++ -std=c++17 -O2 -ISource tools/render_previews.cpp Source/core/SliceEngine.cpp -o render_previews
//   ./render_previews previews/audio
//
// The source loop is synthesised here (a chiptune-style arp, bass and drums at
// 140 BPM), so the repo needs no third-party samples.
#include "core/SliceEngine.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <random>
#include <string>
#include <vector>

using namespace echoscape;

static constexpr double kSR = 48000.0;
static constexpr double kBPM = 140.0;
static constexpr double kPi = 3.14159265358979323846;

static double midiHz (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }

// ---------------------------------------------------------------- source loop
static SampleData makeLoop()
{
    const double beats = 8.0;                              // 2 bars of 4/4
    const auto frames = (std::size_t) std::llround (beats * 60.0 / kBPM * kSR);
    SampleData s;
    s.sampleRate = kSR;
    s.path = "chiptune-arp-140bpm.wav";
    s.channels.assign (2, std::vector<float> (frames, 0.0f));
    auto& L = s.channels[0];
    auto& R = s.channels[1];
    const double spb = 60.0 / kBPM * kSR;                  // samples per beat

    // Am - F - C - G, one chord per half bar
    const int chords[4][4] = { { 57, 60, 64, 69 }, { 53, 57, 60, 65 }, { 48, 52, 55, 60 }, { 55, 59, 62, 67 } };
    const int arpOrder[8] = { 0, 1, 2, 3, 2, 1, 3, 2 };

    // arp: 16th notes, 25% pulse, an octave jump on every 4th note
    for (int step = 0; step < 32; ++step)
    {
        const int chord = step / 8;
        double note = chords[chord][arpOrder[step % 8]] + 12;
        if (step % 4 == 3) note += 12;
        const double hz = midiHz (note);
        const auto start = (std::size_t) (step * spb / 4.0);
        const auto len = (std::size_t) (spb / 4.0);
        const double pan = (step % 2) ? 0.35 : -0.35;
        for (std::size_t i = 0; i < len && start + i < frames; ++i)
        {
            const double t = i / kSR;
            const double phase = std::fmod (t * hz, 1.0);
            const double pulse = phase < 0.25 ? 1.0 : -1.0;
            const double env = std::exp (-t * 14.0) * std::min (1.0, i / 60.0);
            const double v = 0.16 * pulse * env;
            L[start + i] += (float) (v * (1.0 - pan));
            R[start + i] += (float) (v * (1.0 + pan));
        }
    }

    // bass: triangle on the chord root, 8th notes
    for (int step = 0; step < 16; ++step)
    {
        const double hz = midiHz (chords[step / 4][0] - 12);
        const auto start = (std::size_t) (step * spb / 2.0);
        const auto len = (std::size_t) (spb / 2.0 * 0.9);
        for (std::size_t i = 0; i < len && start + i < frames; ++i)
        {
            const double t = i / kSR;
            const double ph = std::fmod (t * hz, 1.0);
            const double tri = 4.0 * std::abs (ph - 0.5) - 1.0;
            const double env = std::min (1.0, i / 80.0) * std::min (1.0, (len - i) / 300.0);
            const float v = (float) (0.22 * tri * env);
            L[start + i] += v; R[start + i] += v;
        }
    }

    // drums
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> noise (-1.0, 1.0);
    auto hit = [&] (double beat, double seconds, const std::function<double (double, double)>& voice)
    {
        const auto start = (std::size_t) (beat * spb);
        const auto len = (std::size_t) (seconds * kSR);
        for (std::size_t i = 0; i < len && start + i < frames; ++i)
        {
            const float v = (float) voice (i / kSR, noise (rng));
            L[start + i] += v; R[start + i] += v;
        }
    };
    for (int b = 0; b < 8; ++b)
    {
        if (b % 2 == 0)   // kick
            hit (b, 0.35, [] (double t, double) { return 0.9 * std::sin (2 * kPi * (50 * t + 90 * (1 - std::exp (-t * 30)) / 30)) * std::exp (-t * 9); });
        else              // snare
            hit (b, 0.22, [] (double t, double n) { return (0.45 * n + 0.25 * std::sin (2 * kPi * 190 * t)) * std::exp (-t * 18); });
        hit (b + 0.5, 0.05, [] (double t, double n) { return 0.18 * n * std::exp (-t * 70); });   // hat
    }
    hit (7.75, 0.1, [] (double t, double n) { return 0.3 * n * std::exp (-t * 30); });

    // soft clip
    for (auto* ch : { &L, &R })
        for (auto& x : *ch) x = (float) std::tanh (x * 1.2);
    return s;
}

// ------------------------------------------------------------------ helpers
static void writeWav (const std::string& path, const std::vector<float>& L, const std::vector<float>& R)
{
    std::ofstream f (path, std::ios::binary);
    auto u32 = [&] (std::uint32_t v) { f.write ((const char*) &v, 4); };
    auto u16 = [&] (std::uint16_t v) { f.write ((const char*) &v, 2); };
    const auto n = (std::uint32_t) L.size();
    f.write ("RIFF", 4); u32 (36 + n * 4); f.write ("WAVEfmt ", 8);
    u32 (16); u16 (1); u16 (2); u32 ((std::uint32_t) kSR); u32 ((std::uint32_t) kSR * 4); u16 (4); u16 (16);
    f.write ("data", 4); u32 (n * 4);
    for (std::uint32_t i = 0; i < n; ++i)
        for (float x : { L[i], R[i] })
        {
            const auto v = (std::int16_t) std::lround (std::max (-1.0f, std::min (1.0f, x)) * 32767.0f);
            f.write ((const char*) &v, 2);
        }
}

// Render `bars` bars, calling `atBar(bar)` at every bar line so a pattern can
// change mid-render (like pressing a pad on the MPC).
static void render (SliceTrack& t, const SliceTrack::RenderParams& p, int bars,
                    const std::function<void (int)>& atBar, std::vector<float>& L, std::vector<float>& R)
{
    const double beats = bars * 4.0;
    const auto total = (std::size_t) std::llround (beats * 60.0 / kBPM * kSR);
    L.assign (total, 0.0f);
    R.assign (total, 0.0f);
    const double beatsPerSample = kBPM / 60.0 / kSR;
    int lastBar = -1;
    for (std::size_t pos = 0; pos < total; pos += 256)
    {
        const int n = (int) std::min<std::size_t> (256, total - pos);
        const double ppq = pos * beatsPerSample;
        const int bar = (int) (ppq / 4.0);
        if (bar != lastBar) { lastBar = bar; if (atBar) atBar (bar); }
        t.render (L.data() + pos, R.data() + pos, n, ppq, kBPM, kSR, true, p);
    }
}

int main (int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : ".";
    const auto loop = makeLoop();
    writeWav (out + "/00-source-loop.wav", loop.channels[0], loop.channels[1]);

    SliceTrack t;
    t.setSample (&loop);
    SliceTrack::RenderParams p;
    p.numSlices = 16;
    p.loopBeats = 8.0;
    p.gain = 0.9f;

    std::mt19937 rng (2026);
    std::vector<float> L, R;

    t.resetPattern();
    t.randomize (16, 0.6f, 0.2f, 0.25f, rng);
    render (t, p, 4, {}, L, R);
    writeWav (out + "/01-shuffle.wav", L, R);

    t.scramble (16, rng);
    render (t, p, 4, {}, L, R);
    writeWav (out + "/02-scramble.wav", L, R);

    // only reverse/stutter, original slice order
    t.resetPattern();
    for (int i = 0; i < 16; ++i)
        t.setFlags (i, (i % 4 == 3) ? kStutter : ((i % 8 == 6) ? kReverse : 0));
    render (t, p, 4, {}, L, R);
    writeWav (out + "/03-reverse-stutter.wav", L, R);

    // a short performance: original, shuffle, shuffle, scramble, 32 slices, back to original
    render (t, p, 12, [&] (int bar)
    {
        switch (bar)
        {
            case 0:  p.numSlices = 16; t.resetPattern(); break;
            case 2:  t.randomize (16, 0.5f, 0.15f, 0.2f, rng); break;
            case 4:  t.randomize (16, 0.8f, 0.3f, 0.35f, rng); break;
            case 6:  t.scramble (16, rng); break;
            case 8:  p.numSlices = 32; t.resetPattern(); t.randomize (32, 0.7f, 0.2f, 0.4f, rng); break;
            case 10: p.numSlices = 16; t.resetPattern(); break;
            default: break;
        }
    }, L, R);
    writeWav (out + "/04-performance.wav", L, R);

    std::printf ("wrote previews to %s\n", out.c_str());
    return 0;
}
