#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>

const juce::StringArray LoopShifterProcessor::sliceChoices { "8", "16", "32" };
const juce::StringArray LoopShifterProcessor::barChoices   { "1", "2", "4", "8" };

static constexpr double kMaxSampleSeconds = 300.0;   // keep RAM use sane on the MPC
static constexpr juce::uint32 kRetireMs   = 2000;    // grace period before freeing audio

juce::String LoopShifterProcessor::pid (int track, const char* name)
{
    return "t" + juce::String (track + 1) + "_" + name;
}

juce::AudioProcessorValueTreeState::ParameterLayout LoopShifterProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    for (int t = 0; t < kNumTracks; ++t)
    {
        const String n = "T" + String (t + 1) + " ";
        auto group = std::make_unique<AudioProcessorParameterGroup> ("track" + String (t + 1), "Track " + String (t + 1), "|");
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (t, "gain"), 1 }, n + "Level",
                                                                NormalisableRange<float> (0.0f, 1.5f), 0.8f));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (t, "pan"), 1 }, n + "Pan",
                                                                NormalisableRange<float> (-1.0f, 1.0f), 0.0f));
        group->addChild (std::make_unique<AudioParameterChoice> (ParameterID { pid (t, "slices"), 1 }, n + "Slices", sliceChoices, 1));
        group->addChild (std::make_unique<AudioParameterChoice> (ParameterID { pid (t, "bars"), 1 }, n + "Bars", barChoices, 0));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (t, "amount"), 1 }, n + "Shuffle Amount",
                                                                NormalisableRange<float> (0.0f, 1.0f), 0.5f));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (t, "reverse"), 1 }, n + "Reverse Chance",
                                                                NormalisableRange<float> (0.0f, 1.0f), 0.15f));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (t, "stutter"), 1 }, n + "Stutter Chance",
                                                                NormalisableRange<float> (0.0f, 1.0f), 0.15f));
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { pid (t, "mute"), 1 }, n + "Mute", false));
        // Rising edge = shuffle. Map to a Q-Link or automate it from the MPC.
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { pid (t, "shuffle"), 1 }, n + "Shuffle Trigger", false));
        layout.add (std::move (group));
    }

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "master", 1 }, "Master",
                                                       NormalisableRange<float> (0.0f, 1.5f), 1.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "preview", 1 }, "Preview Level",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.7f));
    return layout;
}

LoopShifterProcessor::LoopShifterProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LoopShifter", createLayout())
{
    formatManager.registerBasicFormats();   // WAV, AIFF, FLAC, Ogg (+ MP3 if JUCE_USE_MP3AUDIOFORMAT=1)

    for (int t = 0; t < kNumTracks; ++t)
    {
        auto& p = params[(size_t) t];
        p.gain    = apvts.getRawParameterValue (pid (t, "gain"));
        p.pan     = apvts.getRawParameterValue (pid (t, "pan"));
        p.slices  = apvts.getRawParameterValue (pid (t, "slices"));
        p.bars    = apvts.getRawParameterValue (pid (t, "bars"));
        p.amount  = apvts.getRawParameterValue (pid (t, "amount"));
        p.reverse = apvts.getRawParameterValue (pid (t, "reverse"));
        p.stutter = apvts.getRawParameterValue (pid (t, "stutter"));
        p.mute    = apvts.getRawParameterValue (pid (t, "mute"));
        p.shuffle = apvts.getRawParameterValue (pid (t, "shuffle"));
        prevSlices[(size_t) t].store (1);
        loadGen[(size_t) t].store (0);
    }
    masterGain  = apvts.getRawParameterValue ("master");
    previewGain = apvts.getRawParameterValue ("preview");

    browser.loadPlaces (placesFile().getFullPathName().toStdString());
    startTimer (100);
}

LoopShifterProcessor::~LoopShifterProcessor()
{
    stopTimer();
    loader.removeAllJobs (true, 4000);
    previewLoader.removeAllJobs (true, 4000);
    for (auto& t : tracks) t.setSample (nullptr);
    previewSample.store (nullptr);
    saveBrowserPlaces();
}

juce::File LoopShifterProcessor::placesFile() const
{
    // Prefer the app-data folder; on a read-only system fall back to the
    // first writable MPC drive so favourites survive a reboot.
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("ECHOSCAPE").getChildFile ("LoopShifter");
    if (dir.createDirectory().wasOk() && dir.hasWriteAccess())
        return dir.getChildFile ("browser-places.txt");

    for (auto& d : browser.drives())
    {
        auto alt = juce::File (juce::String (d.path.string())).getChildFile ("ECHOSCAPE").getChildFile ("LoopShifter");
        if (alt.createDirectory().wasOk() && alt.hasWriteAccess())
            return alt.getChildFile ("browser-places.txt");
    }
    return dir.getChildFile ("browser-places.txt");
}

void LoopShifterProcessor::saveBrowserPlaces()
{
    browser.savePlaces (placesFile().getFullPathName().toStdString());
}

// ============================================================== audio thread
void LoopShifterProcessor::prepareToPlay (double, int samplesPerBlock)
{
    scratch.setSize (2, juce::jmax (1, samplesPerBlock), false, true, false);
    previewPos = 0.0;
}

bool LoopShifterProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void LoopShifterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    // MPC pads: C1..D#1 (36-39) shuffle tracks 1-4, E1..G1 (40-43) reset them.
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isNoteOn()) continue;
        const int note = m.getNoteNumber();
        if (note >= 36 && note < 36 + kNumTracks)
        {
            const int t = note - 36;
            tracks[(size_t) t].randomize (getNumSlices (t), params[(size_t) t].amount->load(),
                                          params[(size_t) t].reverse->load(), params[(size_t) t].stutter->load(), audioRng);
        }
        else if (note >= 40 && note < 40 + kNumTracks)
        {
            tracks[(size_t) (note - 40)].resetPattern();
        }
    }
    midi.clear();

    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
        }
    lastBpm.store (bpm);

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : L;
    const double sr = getSampleRate();

    for (int t = 0; t < kNumTracks; ++t)
    {
        auto& p = params[(size_t) t];

        const int slicesIdx = (int) p.slices->load();
        if (prevSlices[(size_t) t].exchange (slicesIdx) != slicesIdx)
            tracks[(size_t) t].resetPattern();

        const bool trig = p.shuffle->load() > 0.5f;
        if (trig && ! prevShuffle[(size_t) t])
            tracks[(size_t) t].randomize (getNumSlices (t), p.amount->load(), p.reverse->load(), p.stutter->load(), audioRng);
        prevShuffle[(size_t) t] = trig;

        echoscape::SliceTrack::RenderParams rp;
        rp.numSlices = getNumSlices (t);
        rp.loopBeats = 4.0 * barChoices[juce::jlimit (0, barChoices.size() - 1, (int) p.bars->load())].getIntValue();
        rp.gain = p.gain->load();
        rp.pan  = p.pan->load();
        rp.mute = p.mute->load() > 0.5f;
        tracks[(size_t) t].render (L, R, n, ppq, bpm, sr, playing, rp);
    }

    // Browser preview: plays the file once at its own pitch.
    if (previewRestart.exchange (false)) previewPos = 0.0;
    if (auto* ps = previewSample.load (std::memory_order_acquire))
    {
        const auto frames = ps->numFrames();
        const double step = ps->sampleRate / sr;
        const float g = previewGain->load();
        const float* c0 = ps->channels[0].data();
        const float* c1 = ps->numChannels() > 1 ? ps->channels[1].data() : c0;
        for (int i = 0; i < n && previewPos < (double) frames - 1.0; ++i)
        {
            const auto i0 = (size_t) previewPos;
            const float f = (float) (previewPos - (double) i0);
            const float a = c0[i0] + f * (c0[i0 + 1] - c0[i0]);
            const float b = c1[i0] + f * (c1[i0 + 1] - c1[i0]);
            if (L == R) L[i] += 0.5f * (a + b) * g;
            else { L[i] += a * g; R[i] += b * g; }
            previewPos += step;
        }
    }

    buffer.applyGain (masterGain->load());
}

int LoopShifterProcessor::getNumSlices (int t) const
{
    const int idx = juce::jlimit (0, sliceChoices.size() - 1, (int) params[(size_t) t].slices->load());
    return sliceChoices[idx].getIntValue();
}

// ========================================================= loading / preview
LoopShifterProcessor::SamplePtr LoopShifterProcessor::decode (const juce::File& f, juce::String& error)
{
    if (! f.existsAsFile()) { error = "File not found"; return {}; }

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (f));
    if (reader == nullptr) { error = "Unsupported file"; return {}; }

    const auto len = reader->lengthInSamples;
    if (len <= 0 || reader->sampleRate <= 0) { error = "Empty file"; return {}; }
    if ((double) len / reader->sampleRate > kMaxSampleSeconds) { error = "Longer than 5 minutes"; return {}; }

    const int nch = juce::jlimit (1, 2, (int) reader->numChannels);
    juce::AudioBuffer<float> buf (nch, (int) len);
    if (! reader->read (&buf, 0, (int) len, 0, true, nch > 1)) { error = "Read error"; return {}; }

    auto sd = std::make_shared<echoscape::SampleData>();
    sd->sampleRate = reader->sampleRate;
    sd->path = f.getFullPathName().toStdString();
    for (int ch = 0; ch < nch; ++ch)
        sd->channels.emplace_back (buf.getReadPointer (ch), buf.getReadPointer (ch) + len);
    return sd;
}

void LoopShifterProcessor::setTrackInfo (int t, Status s, const juce::File& f, const juce::String& msg)
{
    const juce::ScopedLock sl (infoLock);
    auto& i = info[(size_t) t];
    i.status = s;
    i.path = f.getFullPathName();
    i.name = f.getFileNameWithoutExtension();
    i.message = msg;
}

LoopShifterProcessor::TrackInfo LoopShifterProcessor::getTrackInfo (int t) const
{
    const juce::ScopedLock sl (infoLock);
    return info[(size_t) t];
}

void LoopShifterProcessor::loadSampleAsync (int t, const juce::File& file, bool autoDetectBars)
{
    if (t < 0 || t >= kNumTracks) return;
    const int gen = ++loadGen[(size_t) t];
    setTrackInfo (t, Status::Loading, file);

    loader.addJob ([this, t, file, gen, autoDetectBars]
    {
        juce::String err;
        auto s = decode (file, err);
        if (loadGen[(size_t) t].load() != gen) return;          // superseded by a newer load

        if (s == nullptr)
        {
            setTrackInfo (t, file.existsAsFile() ? Status::Error : Status::Missing, file, err);
            return;
        }
        if (autoDetectBars)
        {
            const int bars = echoscape::SliceTrack::guessBars (s->durationSeconds(), lastBpm.load());
            const juce::ScopedLock sl (infoLock);
            pendingBars[(size_t) t] = barChoices.indexOf (juce::String (bars));
        }
        publishTrackSample (t, std::move (s));
        setTrackInfo (t, Status::Ready, file);
    });
}

void LoopShifterProcessor::clearTrack (int t)
{
    ++loadGen[(size_t) t];
    publishTrackSample (t, nullptr);
    const juce::ScopedLock sl (infoLock);
    info[(size_t) t] = {};
}

void LoopShifterProcessor::retire (SamplePtr p)
{
    if (p != nullptr) retired.emplace_back (std::move (p), juce::Time::getMillisecondCounter());
}

void LoopShifterProcessor::publishTrackSample (int t, SamplePtr s)
{
    const juce::ScopedLock sl (ownLock);
    tracks[(size_t) t].setSample (s.get());
    retire (std::move (owned[(size_t) t]));
    owned[(size_t) t] = std::move (s);
}

void LoopShifterProcessor::previewFile (const juce::File& file)
{
    const int gen = ++previewGen;
    previewLoader.removeAllJobs (false, 0);
    previewLoader.addJob ([this, file, gen]
    {
        juce::String err;
        auto s = decode (file, err);
        if (previewGen.load() != gen || s == nullptr) return;
        const juce::ScopedLock sl (ownLock);
        previewSample.store (s.get(), std::memory_order_release);
        previewRestart.store (true);
        retire (std::move (ownedPreview));
        ownedPreview = std::move (s);
    });
}

void LoopShifterProcessor::stopPreview()
{
    ++previewGen;
    const juce::ScopedLock sl (ownLock);
    previewSample.store (nullptr);
    retire (std::move (ownedPreview));
    ownedPreview = nullptr;
}

bool LoopShifterProcessor::isPreviewing() const
{
    return previewSample.load() != nullptr;
}

void LoopShifterProcessor::timerCallback()
{
    {   // free audio the audio thread can no longer be touching
        const juce::ScopedLock sl (ownLock);
        const auto now = juce::Time::getMillisecondCounter();
        retired.erase (std::remove_if (retired.begin(), retired.end(),
                                       [now] (const auto& r) { return now - r.second > kRetireMs; }),
                       retired.end());
    }

    // apply auto-detected loop length (parameters must change on this thread)
    std::array<int, kNumTracks> bars;
    {
        const juce::ScopedLock sl (infoLock);
        bars = pendingBars;
        pendingBars.fill (-1);
    }
    for (int t = 0; t < kNumTracks; ++t)
        if (bars[(size_t) t] >= 0)
            if (auto* p = apvts.getParameter (pid (t, "bars")))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) bars[(size_t) t]));
}

// ===================================================================== shuffle
void LoopShifterProcessor::shuffleTrack (int t)
{
    auto& p = params[(size_t) t];
    tracks[(size_t) t].randomize (getNumSlices (t), p.amount->load(), p.reverse->load(), p.stutter->load(), uiRng);
}

void LoopShifterProcessor::scrambleTrack (int t) { tracks[(size_t) t].scramble (getNumSlices (t), uiRng); }
void LoopShifterProcessor::resetTrack (int t)    { tracks[(size_t) t].resetPattern(); }

// ======================================================================= state
void LoopShifterProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    juce::ValueTree tracksTree ("TRACKS");
    for (int t = 0; t < kNumTracks; ++t)
    {
        juce::ValueTree tr ("TRACK");
        tr.setProperty ("index", t, nullptr);
        tr.setProperty ("path", getTrackInfo (t).path, nullptr);
        tr.setProperty ("pattern", juce::String (tracks[(size_t) t].serialize()), nullptr);
        tracksTree.appendChild (tr, nullptr);
    }
    if (auto old = state.getChildWithName ("TRACKS"); old.isValid())
        state.removeChild (old, nullptr);
    state.appendChild (tracksTree, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void LoopShifterProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType (apvts.state.getType())) return;

    auto tracksTree = state.getChildWithName ("TRACKS").createCopy();
    if (tracksTree.isValid())
        state.removeChild (state.getChildWithName ("TRACKS"), nullptr);
    apvts.replaceState (state);

    // Don't let the "slices changed" check wipe the restored patterns.
    for (int t = 0; t < kNumTracks; ++t)
        prevSlices[(size_t) t].store ((int) params[(size_t) t].slices->load());

    if (! tracksTree.isValid()) return;
    for (auto tr : tracksTree)
    {
        const int t = tr.getProperty ("index", -1);
        if (t < 0 || t >= kNumTracks) continue;
        tracks[(size_t) t].deserialize (tr.getProperty ("pattern").toString().toStdString());

        const juce::String path = tr.getProperty ("path").toString();
        if (path.isEmpty()) { clearTrack (t); continue; }

        const juce::File f (path);
        if (f.existsAsFile()) loadSampleAsync (t, f, false);   // keep the saved bar length
        else { publishTrackSample (t, nullptr); setTrackInfo (t, Status::Missing, f, "File not found"); }
    }
}

juce::AudioProcessorEditor* LoopShifterProcessor::createEditor()
{
    return new LoopShifterEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LoopShifterProcessor();
}
