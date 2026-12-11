#include "PluginEditor.h"
#include "ui/Theme.h"

using echoscape::kReverse;
using echoscape::kStutter;
using echoscape::kStepMute;

// ================================================================== StepGrid
int StepGrid::cellAt (juce::Point<int> pt) const
{
    const int ns = proc.getNumSlices (t);
    const int cols = juce::jmin (ns, 16);
    const int rows = (ns + cols - 1) / cols;
    const float cw = (float) getWidth() / cols, ch = (float) getHeight() / rows;
    const int c = juce::jlimit (0, cols - 1, (int) (pt.x / cw));
    const int r = juce::jlimit (0, rows - 1, (int) (pt.y / ch));
    return juce::jmin (ns - 1, r * cols + c);
}

void StepGrid::paint (juce::Graphics& g)
{
    auto& tr = proc.getTrack (t);
    const int ns = proc.getNumSlices (t);
    const int cols = juce::jmin (ns, 16);
    const int rows = (ns + cols - 1) / cols;
    const float cw = (float) getWidth() / cols, ch = (float) getHeight() / rows;
    const int playing = proc.getPlayingStep (t);

    for (int i = 0; i < ns; ++i)
    {
        const auto cell = juce::Rectangle<float> ((i % cols) * cw, (i / cols) * ch, cw, ch).reduced (2.0f);
        const int slice = ((tr.getSlice (i) % ns) + ns) % ns;
        const auto f = tr.getFlags (i);
        const bool moved = slice != i;

        auto fill = (f & kStepMute) ? Theme::bg : (moved ? Theme::cell.brighter (0.15f) : Theme::cell);
        if (i == playing) fill = Theme::accent;
        g.setColour (fill);
        g.fillRoundedRectangle (cell, 4.0f);

        if (i % 4 == 0 && i != playing)
        {
            g.setColour (Theme::textDim.withAlpha (0.4f));
            g.fillRect (cell.getX(), cell.getY(), 2.0f, cell.getHeight());
        }

        const auto bar = cell.withTop (cell.getBottom() - 5.0f);
        if (f & kReverse) { g.setColour (Theme::reverse); g.fillRect (bar.withTrimmedRight (bar.getWidth() * 0.5f)); }
        if (f & kStutter) { g.setColour (Theme::stutter); g.fillRect (bar.withTrimmedLeft (bar.getWidth() * 0.5f)); }

        g.setColour (i == playing ? Theme::bg : ((f & kStepMute) ? Theme::textDim : Theme::text));
        g.setFont (Theme::font (juce::jmin (16.0f, ch * 0.4f), moved));
        g.drawText ((f & kStepMute) ? juce::String ("-") : juce::String (slice + 1), cell, juce::Justification::centred);
    }
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    dragCell = cellAt (e.getPosition());
    dragStartSlice = proc.getTrack (t).getSlice (dragCell);
    dragged = false;
}

void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragCell < 0) return;
    const int steps = -e.getDistanceFromDragStartY() / 14;
    if (steps == 0 && ! dragged) return;
    dragged = true;
    const int ns = proc.getNumSlices (t);
    proc.getTrack (t).setSlice (dragCell, (((dragStartSlice + steps) % ns) + ns) % ns);
    repaint();
}

void StepGrid::mouseUp (const juce::MouseEvent&)
{
    if (dragCell >= 0 && ! dragged)
    {
        auto& tr = proc.getTrack (t);
        static constexpr std::uint8_t cycle[] = { 0, kReverse, kStutter, kReverse | kStutter, kStepMute };
        const auto f = tr.getFlags (dragCell);
        int idx = 0;
        for (int i = 0; i < 5; ++i) if (cycle[i] == f) idx = i;
        tr.setFlags (dragCell, cycle[(idx + 1) % 5]);
        repaint();
    }
    dragCell = -1;
}

// ================================================================ TrackStrip
TrackStrip::TrackStrip (LoopShifterProcessor& p, int track, std::function<void (int)> openBrowser)
    : proc (p), t (track), grid (p, track)
{
    addAndMakeVisible (grid);

    for (auto* b : { &fileBtn, &loadBtn, &shuffleBtn, &scrambleBtn, &resetBtn })
        addAndMakeVisible (b);
    addAndMakeVisible (muteBtn);

    fileBtn.onClick     = [openBrowser, track] { openBrowser (track); };
    loadBtn.onClick     = [openBrowser, track] { openBrowser (track); };
    shuffleBtn.onClick  = [this] { proc.shuffleTrack (t); grid.repaint(); };
    scrambleBtn.onClick = [this] { proc.scrambleTrack (t); grid.repaint(); };
    resetBtn.onClick    = [this] { proc.resetTrack (t); grid.repaint(); };
    shuffleBtn.setColour (juce::TextButton::buttonColourId, Theme::accent.darker (0.4f));

    slicesBox.addItemList (LoopShifterProcessor::sliceChoices, 1);
    barsBox.addItemList (LoopShifterProcessor::barChoices, 1);
    for (auto* c : { &slicesBox, &barsBox }) addAndMakeVisible (c);
    slicesLbl.setText ("Slices", juce::dontSendNotification);
    barsLbl.setText ("Bars", juce::dontSendNotification);
    for (auto* l : { &slicesLbl, &barsLbl })
    {
        l->setColour (juce::Label::textColourId, Theme::textDim);
        l->setFont (Theme::font (12.0f));
        addAndMakeVisible (l);
    }

    slicesAtt = std::make_unique<ComboAtt> (proc.apvts, LoopShifterProcessor::pid (t, "slices"), slicesBox);
    barsAtt   = std::make_unique<ComboAtt> (proc.apvts, LoopShifterProcessor::pid (t, "bars"), barsBox);
    muteAtt   = std::make_unique<ButtonAtt> (proc.apvts, LoopShifterProcessor::pid (t, "mute"), muteBtn);

    setupKnob (amount,  amountLbl,  "Amount");
    setupKnob (reverse, reverseLbl, "Reverse");
    setupKnob (stutter, stutterLbl, "Stutter");
    setupKnob (gain,    gainLbl,    "Level");
    setupKnob (pan,     panLbl,     "Pan");

    const std::pair<juce::Slider*, const char*> bindings[] = {
        { &amount, "amount" }, { &reverse, "reverse" }, { &stutter, "stutter" }, { &gain, "gain" }, { &pan, "pan" } };
    for (auto& [s, id] : bindings)
        sliderAtts.push_back (std::make_unique<SliderAtt> (proc.apvts, LoopShifterProcessor::pid (t, id), *s));

    refresh();
}

void TrackStrip::setupKnob (juce::Slider& s, juce::Label& l, const juce::String& text)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setPopupDisplayEnabled (true, true, this);
    addAndMakeVisible (s);
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setFont (Theme::font (12.0f));
    l.setColour (juce::Label::textColourId, Theme::textDim);
    addAndMakeVisible (l);
}

void TrackStrip::refresh()
{
    const auto info = proc.getTrackInfo (t);
    juce::String label;
    switch (info.status)
    {
        case LoopShifterProcessor::Status::Empty:   label = "Tap to load a loop..."; break;
        case LoopShifterProcessor::Status::Loading: label = "Loading " + info.name + "..."; break;
        case LoopShifterProcessor::Status::Ready:   label = info.name; break;
        case LoopShifterProcessor::Status::Missing: label = "Missing: " + info.name + " (tap to find it)"; break;
        case LoopShifterProcessor::Status::Error:   label = info.name + " - " + info.message; break;
    }
    if (label != lastLabel)
    {
        lastLabel = label;
        fileBtn.setButtonText (label);
        fileBtn.setTooltip (info.path);
        fileBtn.setColour (juce::TextButton::textColourOffId,
                           info.status == LoopShifterProcessor::Status::Ready ? Theme::text
                           : (info.status == LoopShifterProcessor::Status::Empty ? Theme::textDim : Theme::stutter));
    }
    grid.repaint();
}

void TrackStrip::paint (juce::Graphics& g)
{
    g.setColour (Theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    g.setColour (t % 2 ? Theme::accent2 : Theme::accent);
    g.setFont (Theme::font (22.0f, true));
    g.drawText (juce::String (t + 1), 8, 6, 26, 32, juce::Justification::centred);
}

void TrackStrip::resized()
{
    auto r = getLocalBounds().reduced (8);
    auto top = r.removeFromTop (34);
    top.removeFromLeft (30);
    loadBtn.setBounds (top.removeFromRight (80));
    top.removeFromRight (6);
    fileBtn.setBounds (top);
    r.removeFromTop (6);

    auto controls = r.removeFromRight (juce::jmin (470, r.getWidth() / 2));
    grid.setBounds (r.reduced (0, 2));

    auto row1 = controls.removeFromTop (controls.getHeight() / 2).reduced (4, 2);
    const int bw = row1.getWidth() / 4;
    shuffleBtn.setBounds (row1.removeFromLeft (bw).reduced (2));
    scrambleBtn.setBounds (row1.removeFromLeft (bw).reduced (2));
    resetBtn.setBounds (row1.removeFromLeft (bw).reduced (2));
    muteBtn.setBounds (row1.reduced (2));

    auto row2 = controls.reduced (4, 0);
    const int kw = row2.getWidth() / 7;
    auto combo = [&] (juce::ComboBox& c, juce::Label& l)
    {
        auto a = row2.removeFromLeft (kw).reduced (2);
        l.setBounds (a.removeFromTop (14));
        c.setBounds (a.withSizeKeepingCentre (a.getWidth(), juce::jmin (30, a.getHeight())));
    };
    combo (slicesBox, slicesLbl);
    combo (barsBox, barsLbl);
    const std::pair<juce::Slider*, juce::Label*> knobs[] = {
        { &amount, &amountLbl }, { &reverse, &reverseLbl }, { &stutter, &stutterLbl }, { &gain, &gainLbl }, { &pan, &panLbl } };
    for (auto [s, l] : knobs)
    {
        auto a = row2.removeFromLeft (kw);
        l->setBounds (a.removeFromBottom (14));
        s->setBounds (a);
    }
}

// ==================================================================== Editor
LoopShifterEditor::LoopShifterEditor (LoopShifterProcessor& p)
    : AudioProcessorEditor (p), proc (p), browser (p)
{
    Theme::apply (lnf);
    setLookAndFeel (&lnf);

    for (int t = 0; t < LoopShifterProcessor::kNumTracks; ++t)
        addAndMakeVisible (strips.add (new TrackStrip (p, t, [this] (int track) { openBrowser (track); })));

    addAndMakeVisible (browseBtn);
    browseBtn.onClick = [this] { openBrowser (0); };

    master.setSliderStyle (juce::Slider::LinearHorizontal);
    master.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible (master);
    masterAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "master", master);

    addChildComponent (browser);
    browser.onClose = [this] { for (auto* s : strips) s->refresh(); };

    setResizable (true, true);
    setResizeLimits (820, 560, 1920, 1200);
    setSize (1000, 680);
    startTimerHz (30);
}

LoopShifterEditor::~LoopShifterEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void LoopShifterEditor::openBrowser (int track)
{
    browser.setBounds (getLocalBounds());
    browser.openForTrack (track);
}

void LoopShifterEditor::timerCallback()
{
    if (! browser.isVisible())
        for (auto* s : strips) s->refresh();
}

void LoopShifterEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);
    g.setColour (Theme::accent);
    g.setFont (Theme::font (24.0f, true));
    g.drawText ("LOOP SHIFTER", 16, 8, 260, 36, juce::Justification::centredLeft);
    g.setColour (Theme::textDim);
    g.setFont (Theme::font (13.0f));
    g.drawText ("ECHOSCAPE", 200, 12, 120, 30, juce::Justification::centredLeft);
    g.drawText ("Grid: drag = change slice, tap = FX", getWidth() - 700, 8, 260, 36, juce::Justification::centredRight);
    g.drawText ("Master", getWidth() - 330, 8, 60, 36, juce::Justification::centredRight);
}

void LoopShifterEditor::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (52).reduced (10, 8);
    browseBtn.setBounds (header.removeFromRight (140));
    header.removeFromRight (10);
    master.setBounds (header.removeFromRight (160));

    r.reduce (10, 4);
    const int h = r.getHeight() / LoopShifterProcessor::kNumTracks;
    for (auto* s : strips) s->setBounds (r.removeFromTop (h).reduced (0, 4));

    if (browser.isVisible()) browser.setBounds (getLocalBounds());
}

bool LoopShifterEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (echoscape::BrowserModel::isAudioFile (f.toStdString())) return true;
    return false;
}

void LoopShifterEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    int track = 0;
    for (int i = 0; i < strips.size(); ++i)
        if (strips[i]->getBounds().contains (x, y)) track = i;

    for (auto& f : files)
        if (echoscape::BrowserModel::isAudioFile (f.toStdString()))
        {
            proc.loadSampleAsync (track, juce::File (f));
            proc.getBrowser().pushRecent (f.toStdString());
            if (++track >= LoopShifterProcessor::kNumTracks) break;   // several files fill the next tracks
        }
}
