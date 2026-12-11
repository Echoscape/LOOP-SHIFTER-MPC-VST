// ECHOSCAPE Loop Shifter - tempo-synced slice shuffler (one track).
// Pure C++17 (no JUCE). render() is real-time safe: no locks, no allocation.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace echoscape
{

struct SampleData
{
    std::vector<std::vector<float>> channels;   // 1 or 2 channels
    double sampleRate = 44100.0;
    std::string path;

    std::size_t numFrames() const { return channels.empty() ? 0 : channels[0].size(); }
    int numChannels() const       { return (int) channels.size(); }
    double durationSeconds() const { return sampleRate > 0 ? (double) numFrames() / sampleRate : 0.0; }
};

enum StepFlag : std::uint8_t
{
    kReverse  = 1,
    kStutter  = 2,
    kStepMute = 4
};

class SliceTrack
{
public:
    static constexpr int kMaxSlices = 32;

    struct RenderParams
    {
        int numSlices = 16;
        double loopBeats = 4.0;   // length of the loaded loop in beats
        float gain = 1.0f;
        float pan = 0.0f;         // -1..1
        bool mute = false;
    };

    SliceTrack() { resetPattern(); }

    // The caller owns the SampleData and must keep it alive while it is set
    // (plus a grace period after replacing it - see the processor).
    void setSample (const SampleData* s)  { sample.store (s, std::memory_order_release); }
    const SampleData* getSample() const   { return sample.load (std::memory_order_acquire); }

    // ---- pattern (safe from any thread) -----------------------------------
    int getSlice (int step) const               { return slices[(size_t) wrap (step)].load(); }
    void setSlice (int step, int slice)         { slices[(size_t) wrap (step)].store ((std::int8_t) wrap (slice)); }
    std::uint8_t getFlags (int step) const      { return flags[(size_t) wrap (step)].load(); }
    void setFlags (int step, std::uint8_t f)    { flags[(size_t) wrap (step)].store (f); }

    void resetPattern()
    {
        for (int i = 0; i < kMaxSlices; ++i) { slices[(size_t) i].store ((std::int8_t) i); flags[(size_t) i].store (0); }
    }

    // Replace each step with a random slice with probability `amount`, then
    // roll reverse / stutter per step. Call from any thread with its own RNG.
    template <class RNG>
    void randomize (int numSlices, float amount, float reverseProb, float stutterProb, RNG& rng)
    {
        numSlices = clampSlices (numSlices);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        std::uniform_int_distribution<int> pick (0, numSlices - 1);
        for (int i = 0; i < numSlices; ++i)
        {
            if (u (rng) < amount) slices[(size_t) i].store ((std::int8_t) pick (rng));
            std::uint8_t f = 0;
            if (u (rng) < reverseProb) f |= kReverse;
            if (u (rng) < stutterProb) f |= kStutter;
            flags[(size_t) i].store (f);
        }
    }

    // Full permutation: every slice plays exactly once, in a new order.
    template <class RNG>
    void scramble (int numSlices, RNG& rng)
    {
        numSlices = clampSlices (numSlices);
        std::array<std::int8_t, kMaxSlices> p {};
        for (int i = 0; i < numSlices; ++i) p[(size_t) i] = (std::int8_t) i;
        for (int i = numSlices - 1; i > 0; --i)
        {
            std::uniform_int_distribution<int> d (0, i);
            std::swap (p[(size_t) i], p[(size_t) d (rng)]);
        }
        for (int i = 0; i < numSlices; ++i) { slices[(size_t) i].store (p[(size_t) i]); flags[(size_t) i].store (0); }
    }

    std::string serialize() const;
    bool deserialize (const std::string& s);

    // Adds this track's audio into L/R (R may equal L for mono output).
    void render (float* L, float* R, int numFrames, double ppqStart, double bpm,
                 double hostSampleRate, bool playing, const RenderParams& p);

    int playingStep() const { return currentStep.load (std::memory_order_relaxed); }

    // Best guess of loop length (1, 2, 4 or 8 bars of 4/4) at the given tempo.
    static int guessBars (double durationSeconds, double bpm);

private:
    static int wrap (int i)         { return ((i % kMaxSlices) + kMaxSlices) % kMaxSlices; }
    static int clampSlices (int n)  { return n < 1 ? 1 : (n > kMaxSlices ? kMaxSlices : n); }

    std::atomic<const SampleData*> sample { nullptr };
    std::array<std::atomic<std::int8_t>, kMaxSlices> slices;
    std::array<std::atomic<std::uint8_t>, kMaxSlices> flags;
    std::atomic<int> currentStep { -1 };
};

} // namespace echoscape
