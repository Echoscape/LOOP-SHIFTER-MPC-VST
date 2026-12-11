#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include "core/BrowserModel.h"
#include "core/SliceEngine.h"

#include <array>
#include <memory>
#include <random>
#include <vector>

class LoopShifterProcessor : public juce::AudioProcessor,
                             private juce::Timer
{
public:
    static constexpr int kNumTracks = 4;
    static const juce::StringArray sliceChoices;   // "8", "16", "32"
    static const juce::StringArray barChoices;     // "1", "2", "4", "8"

    LoopShifterProcessor();
    ~LoopShifterProcessor() override;

    // ---- AudioProcessor ---------------------------------------------------
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }
    const juce::String getName() const override         { return "Loop Shifter"; }
    bool acceptsMidi() const override                   { return true; }
    bool producesMidi() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.0; }
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- used by the editor (message thread) ------------------------------
    enum class Status { Empty, Loading, Ready, Missing, Error };
    struct TrackInfo
    {
        juce::String name, path, message;
        Status status = Status::Empty;
    };

    void loadSampleAsync (int track, const juce::File& file, bool autoDetectBars = true);
    void clearTrack (int track);
    TrackInfo getTrackInfo (int track) const;

    void previewFile (const juce::File& file);
    void stopPreview();
    bool isPreviewing() const;

    void shuffleTrack (int track);
    void scrambleTrack (int track);
    void resetTrack (int track);
    echoscape::SliceTrack& getTrack (int t)     { return tracks[(size_t) t]; }
    int getNumSlices (int track) const;
    int getPlayingStep (int track) const        { return tracks[(size_t) track].playingStep(); }

    echoscape::BrowserModel& getBrowser()       { return browser; }
    void saveBrowserPlaces();

    static juce::String pid (int track, const char* name);
    juce::AudioProcessorValueTreeState apvts;

private:
    using SamplePtr = std::shared_ptr<const echoscape::SampleData>;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    SamplePtr decode (const juce::File& f, juce::String& error);
    void publishTrackSample (int track, SamplePtr s);
    void setTrackInfo (int track, Status s, const juce::File& f, const juce::String& msg = {});
    void retire (SamplePtr p);
    void timerCallback() override;
    juce::File placesFile() const;

    std::array<echoscape::SliceTrack, kNumTracks> tracks;

    struct TrackParams
    {
        std::atomic<float>* gain = nullptr; std::atomic<float>* pan = nullptr;
        std::atomic<float>* slices = nullptr; std::atomic<float>* bars = nullptr;
        std::atomic<float>* amount = nullptr; std::atomic<float>* reverse = nullptr;
        std::atomic<float>* stutter = nullptr; std::atomic<float>* mute = nullptr;
        std::atomic<float>* shuffle = nullptr;
    };
    std::array<TrackParams, kNumTracks> params;
    std::atomic<float>* masterGain = nullptr;
    std::atomic<float>* previewGain = nullptr;

    std::array<bool, kNumTracks> prevShuffle {};
    std::array<std::atomic<int>, kNumTracks> prevSlices;
    std::mt19937 audioRng { 0x5eed }, uiRng { std::random_device{}() };

    // Ownership of decoded audio (message/loader threads only, under ownLock).
    juce::CriticalSection ownLock;
    std::array<SamplePtr, kNumTracks> owned;
    SamplePtr ownedPreview;
    std::vector<std::pair<SamplePtr, juce::uint32>> retired;

    std::atomic<const echoscape::SampleData*> previewSample { nullptr };
    std::atomic<bool> previewRestart { false };
    double previewPos = 0.0;

    mutable juce::CriticalSection infoLock;
    std::array<TrackInfo, kNumTracks> info;
    std::array<int, kNumTracks> pendingBars { -1, -1, -1, -1 };   // guarded by infoLock
    std::array<std::atomic<int>, kNumTracks> loadGen;
    std::atomic<int> previewGen { 0 };
    std::atomic<double> lastBpm { 120.0 };

    juce::AudioBuffer<float> scratch;
    juce::AudioFormatManager formatManager;
    echoscape::BrowserModel browser;

    // Declared last so they are destroyed first (jobs touch the members above).
    juce::ThreadPool loader { 1 };
    juce::ThreadPool previewLoader { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopShifterProcessor)
};
