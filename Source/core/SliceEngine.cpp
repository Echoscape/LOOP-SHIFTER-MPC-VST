#include "SliceEngine.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace echoscape
{

void SliceTrack::render (float* L, float* R, int numFrames, double ppqStart, double bpm,
                         double sr, bool playing, const RenderParams& p)
{
    const SampleData* s = sample.load (std::memory_order_acquire);
    const int ns = clampSlices (p.numSlices);

    if (! playing || s == nullptr || p.mute || bpm <= 0.0 || sr <= 0.0 || p.loopBeats <= 0.0
        || s->numFrames() < (std::size_t) ns * 8 || s->numChannels() < 1)
    {
        if (! playing || s == nullptr) currentStep.store (-1, std::memory_order_relaxed);
        return;
    }

    std::int8_t sl[kMaxSlices];
    std::uint8_t fl[kMaxSlices];
    for (int i = 0; i < ns; ++i)
    {
        sl[i] = (std::int8_t) (((slices[(size_t) i].load (std::memory_order_relaxed) % ns) + ns) % ns);
        fl[i] = flags[(size_t) i].load (std::memory_order_relaxed);
    }

    const std::size_t frames = s->numFrames();
    const float* c0 = s->channels[0].data();
    const float* c1 = s->numChannels() > 1 ? s->channels[1].data() : c0;

    const double stepBeats      = p.loopBeats / ns;
    const double beatsPerSample = bpm / (60.0 * sr);
    const double stepSamples    = stepBeats / beatsPerSample;
    const double sliceLen       = (double) frames / ns;
    const double fadeLen        = std::min (0.002 * sr, stepSamples * 0.25);

    // Constant-power pan, unity at centre.
    const double angle = (std::clamp ((double) p.pan, -1.0, 1.0) + 1.0) * 0.25 * 3.14159265358979323846;
    const float gl = (float) (std::cos (angle) * std::sqrt (2.0)) * p.gain;
    const float gr = (float) (std::sin (angle) * std::sqrt (2.0)) * p.gain;
    const bool mono = (L == R);

    int lastStep = -1;
    for (int i = 0; i < numFrames; ++i)
    {
        const double ppq   = ppqStart + i * beatsPerSample;
        const double sp    = ppq / stepBeats;
        const double base  = std::floor (sp);
        const long long n  = (long long) base;
        const int step     = (int) (((n % ns) + ns) % ns);
        const double frac  = sp - base;
        lastStep = step;

        const std::uint8_t f = fl[step];
        if (f & kStepMute) continue;

        const int sub          = (f & kStutter) ? 2 : 1;
        const double local     = frac * sub;
        const double subFrac   = local - std::floor (local);
        const double subLen    = stepSamples / sub;
        const double posInSub  = subFrac * subLen;

        double env = 1.0;
        if (fadeLen > 0.0) env = std::min ({ 1.0, posInSub / fadeLen, (subLen - posInSub) / fadeLen });
        if (env <= 0.0) continue;

        const double readLen = sliceLen / sub;
        double pos = subFrac * readLen;           // tempo-synced (repitch) read
        if (f & kReverse) pos = readLen - 1.0 - pos;
        if (pos < 0.0) pos = 0.0;

        const double readPos = sl[step] * sliceLen + pos;
        std::size_t i0 = (std::size_t) readPos;
        if (i0 >= frames) i0 = frames - 1;
        const std::size_t i1 = std::min (i0 + 1, frames - 1);
        const float t = (float) (readPos - (double) i0);

        const float a = c0[i0] + t * (c0[i1] - c0[i0]);
        const float b = c1[i0] + t * (c1[i1] - c1[i0]);
        const float e = (float) env;

        if (mono) L[i] += 0.5f * (a * gl + b * gr) * e;
        else { L[i] += a * gl * e; R[i] += b * gr * e; }
    }
    currentStep.store (lastStep, std::memory_order_relaxed);
}

std::string SliceTrack::serialize() const
{
    std::ostringstream o;
    for (int i = 0; i < kMaxSlices; ++i)
        o << (i ? "," : "") << (int) slices[(size_t) i].load() << ':' << (int) flags[(size_t) i].load();
    return o.str();
}

bool SliceTrack::deserialize (const std::string& s)
{
    std::istringstream in (s);
    std::string item;
    std::array<int, kMaxSlices> sv {}, fv {};
    int count = 0;
    while (std::getline (in, item, ',') && count < kMaxSlices)
    {
        const auto colon = item.find (':');
        if (colon == std::string::npos) return false;
        try
        {
            sv[(size_t) count] = std::stoi (item.substr (0, colon));
            fv[(size_t) count] = std::stoi (item.substr (colon + 1));
        }
        catch (...) { return false; }
        ++count;
    }
    if (count != kMaxSlices) return false;
    for (int i = 0; i < kMaxSlices; ++i)
    {
        slices[(size_t) i].store ((std::int8_t) wrap (sv[(size_t) i]));
        flags[(size_t) i].store ((std::uint8_t) (fv[(size_t) i] & 7));
    }
    return true;
}

int SliceTrack::guessBars (double durationSeconds, double bpm)
{
    if (durationSeconds <= 0.0 || bpm <= 0.0) return 1;
    const double bars = durationSeconds * bpm / 240.0;
    int best = 1;
    double bestErr = 1e9;
    for (int b : { 1, 2, 4, 8 })
    {
        const double err = std::abs (std::log2 (bars / b));
        if (err < bestErr) { bestErr = err; best = b; }
    }
    return best;
}

} // namespace echoscape
