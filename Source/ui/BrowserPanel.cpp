#include "BrowserPanel.h"
#include "../PluginProcessor.h"
#include "Theme.h"

using echoscape::BrowserEntry;
using echoscape::BrowserModel;
namespace fs = echoscape::fs;

static juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
static juce::File toFile (const fs::path& p)   { return juce::File (str (p.string())); }

static juce::String sizeString (std::uintmax_t b)
{
    if (b >= 1024 * 1024) return juce::String ((double) b / (1024.0 * 1024.0), 1) + " MB";
    if (b >= 1024)        return juce::String ((double) b / 1024.0, 0) + " KB";
    return juce::String ((juce::int64) b) + " B";
}

// ---------------------------------------------------------------- search job
class BrowserPanel::SearchJob : public juce::Thread
{
public:
    SearchJob (BrowserPanel& o, fs::path r, std::string q, int g)
        : juce::Thread ("LoopShifter search"), owner (&o), root (std::move (r)), query (std::move (q)), gen (g) {}

    ~SearchJob() override { cancel = true; stopThread (3000); }

    void run() override
    {
        auto results = BrowserModel::searchUnder (root, query, &cancel);
        if (cancel || threadShouldExit()) return;
        juce::MessageManager::callAsync ([sp = owner, g = gen, r = std::move (results)]() mutable
        {
            if (auto* p = sp.getComponent()) p->searchFinished (g, std::move (r));
        });
    }

    std::atomic<bool> cancel { false };

private:
    juce::Component::SafePointer<BrowserPanel> owner;
    fs::path root;
    std::string query;
    int gen;
};

// ====================================================================== panel
BrowserPanel::BrowserPanel (LoopShifterProcessor& p)
    : proc (p), model (p.getBrowser())
{
    setWantsKeyboardFocus (true);

    for (auto* b : { &backBtn, &upBtn, &closeBtn, &favsBtn, &recentBtn, &refreshBtn, &favBtn, &previewBtn, &loadBtn })
        addAndMakeVisible (b);
    addAndMakeVisible (autoPreview);
    addAndMakeVisible (showAllBtn);
    addAndMakeVisible (list);
    addAndMakeVisible (searchBox);
    addAndMakeVisible (pathLabel);
    addAndMakeVisible (infoLabel);
    addAndMakeVisible (targetLabel);

    list.setRowHeight (44);                      // finger-sized rows for the MPC screen
    list.setColour (juce::ListBox::backgroundColourId, Theme::panel);
    list.setOutlineThickness (0);

    searchBox.setTextToShowWhenEmpty ("Search this drive...", Theme::textDim);
    searchBox.setFont (Theme::font (17.0f));
    searchBox.onTextChange = [this] { startTimer (350); };
    searchBox.onReturnKey  = [this] { stopTimer(); startSearch(); };
    searchBox.onEscapeKey  = [this] { searchBox.clear(); cancelSearch(); showCurrentFolder(); };

    pathLabel.setFont (Theme::font (16.0f, true));
    pathLabel.setColour (juce::Label::textColourId, Theme::text);
    infoLabel.setColour (juce::Label::textColourId, Theme::textDim);
    targetLabel.setText ("Load to track:", juce::dontSendNotification);
    targetLabel.setColour (juce::Label::textColourId, Theme::textDim);

    autoPreview.setToggleState (true, juce::dontSendNotification);
    showAllBtn.onClick = [this] { model.setShowAllFiles (showAllBtn.getToggleState()); showCurrentFolder(); };

    backBtn.onClick    = [this] { goBack(); };
    upBtn.onClick      = [this] { goUp(); };
    closeBtn.onClick   = [this] { close(); };
    refreshBtn.onClick = [this] { rebuildDrives(); showCurrentFolder(); };
    favsBtn.onClick    = [this] { showList (Mode::Favourites, BrowserModel::entriesFor (model.favourites()), "Favourites"); };
    recentBtn.onClick  = [this] { showList (Mode::Recent, BrowserModel::entriesFor (model.recents()), "Recently loaded"); };
    favBtn.onClick     = [this] { toggleFavourite(); };
    previewBtn.onClick = [this] { togglePreview(); };
    loadBtn.onClick    = [this] { loadSelected(); };

    for (int i = 0; i < 4; ++i)
    {
        auto& b = targetBtns[(size_t) i];
        b.setButtonText (juce::String (i + 1));
        b.setClickingTogglesState (false);
        b.setColour (juce::TextButton::buttonOnColourId, Theme::accent);
        b.onClick = [this, i] { setTarget (i); };
        addAndMakeVisible (b);
    }
    loadBtn.setColour (juce::TextButton::buttonColourId, Theme::accent.darker (0.3f));

    rebuildDrives();
}

BrowserPanel::~BrowserPanel()
{
    stopTimer();
    searchJob.reset();
}

void BrowserPanel::openForTrack (int track)
{
    setTarget (track);
    rebuildDrives();   // pick up USB sticks / SD cards inserted since last time

    std::error_code ec;
    if (model.currentDir().empty() || ! fs::is_directory (model.currentDir(), ec))
    {
        if (! model.lastFolder().empty() && fs::is_directory (model.lastFolder(), ec))
            model.open (model.lastFolder());
        else if (! drives.empty())
            model.open (drives.front().path);
    }
    if (mode == Mode::Folder) showCurrentFolder();
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
}

void BrowserPanel::close()
{
    cancelSearch();
    proc.stopPreview();
    proc.saveBrowserPlaces();
    setVisible (false);
    if (onClose) onClose();
}

// ------------------------------------------------------------------- drives
void BrowserPanel::rebuildDrives()
{
    model.refreshDrives();
    drives = model.drives();
    driveButtons.clear();
    for (auto& d : drives)
    {
        auto* b = driveButtons.add (new juce::TextButton (str (d.label)));
        b->setTooltip (str (d.path.string()));
        b->onClick = [this, path = d.path]
        {
            searchBox.clear (); cancelSearch();
            showFolder (path);
        };
        addAndMakeVisible (b);
    }
    resized();
}

// --------------------------------------------------------------- navigation
void BrowserPanel::showFolder (const fs::path& dir)
{
    if (model.open (dir)) showCurrentFolder();
}

void BrowserPanel::showCurrentFolder()
{
    if (! model.currentDir().empty()) model.refresh();
    showList (Mode::Folder, model.entries(),
              model.currentDir().empty() ? juce::String ("No drive selected") : str (model.displayPath (model.currentDir())));
}

void BrowserPanel::showList (Mode m, std::vector<BrowserEntry> entries, const juce::String& title)
{
    mode = m;
    items = std::move (entries);
    pathLabel.setText (title, juce::dontSendNotification);
    list.updateContent();
    list.deselectAllRows();
    list.scrollToEnsureRowIsOnscreen (0);
    list.repaint();
    infoLabel.setText (juce::String ((int) items.size()) + " items", juce::dontSendNotification);
    updateButtons();
}

void BrowserPanel::goUp()
{
    if (mode != Mode::Folder) { searchBox.clear(); cancelSearch(); showCurrentFolder(); return; }
    if (model.goUp()) showCurrentFolder();
}

void BrowserPanel::goBack()
{
    if (mode != Mode::Folder) { searchBox.clear(); cancelSearch(); showCurrentFolder(); return; }
    if (model.goBack()) showCurrentFolder();
}

// --------------------------------------------------------------- list model
int BrowserPanel::getNumRows() { return (int) items.size(); }

void BrowserPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) items.size()) return;
    const auto& e = items[(size_t) row];

    g.fillAll (selected ? Theme::accent.withAlpha (0.35f) : (row % 2 ? Theme::panel : Theme::panel.brighter (0.03f)));

    // icon
    auto icon = juce::Rectangle<float> (10.0f, h * 0.25f, 24.0f, h * 0.5f);
    if (e.isFolder)
    {
        g.setColour (Theme::folder);
        g.fillRoundedRectangle (icon.withTrimmedTop (3.0f), 2.0f);
        g.fillRoundedRectangle (icon.withWidth (10.0f).withHeight (5.0f), 1.5f);
    }
    else
    {
        g.setColour (Theme::accent2);
        for (int i = 0; i < 6; ++i)
        {
            const float bh = icon.getHeight() * (0.3f + 0.7f * std::abs (std::sin ((float) (i * 1.7f + 0.6f))));
            g.fillRect (icon.getX() + i * 4.0f, icon.getCentreY() - bh * 0.5f, 2.5f, bh);
        }
    }

    g.setColour (Theme::text);
    g.setFont (Theme::font (17.0f));
    auto textArea = juce::Rectangle<int> (44, 0, w - 44 - 110, h);
    g.drawText (str (e.name), textArea, juce::Justification::centredLeft, true);

    g.setColour (Theme::textDim);
    g.setFont (Theme::font (14.0f));
    juce::String right = e.isFolder ? juce::String (">") : sizeString (e.sizeBytes);
    if (model.isFavourite (e.path)) right = "* " + right;
    g.drawText (right, w - 106, 0, 96, h, juce::Justification::centredRight);

    // in search / places mode show where the file lives
    if (mode != Mode::Folder)
    {
        g.setFont (Theme::font (11.0f));
        g.drawText (str (model.displayPath (e.path.parent_path())), textArea.withTrimmedTop (h - 14),
                    juce::Justification::centredLeft, true);
    }
}

void BrowserPanel::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (row < 0 || row >= (int) items.size()) return;
    const auto e = items[(size_t) row];
    if (e.isFolder)
    {
        // one tap opens folders, like the MPC browser
        searchBox.clear(); cancelSearch();
        showFolder (e.path);
        return;
    }
    if (autoPreview.getToggleState()) proc.previewFile (toFile (e.path));
    updateButtons();
}

void BrowserPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (row >= 0 && row < (int) items.size() && ! items[(size_t) row].isFolder)
        loadSelected();
}

void BrowserPanel::returnKeyPressed (int row)
{
    if (row < 0 || row >= (int) items.size()) return;
    if (items[(size_t) row].isFolder) { searchBox.clear(); showFolder (items[(size_t) row].path); }
    else loadSelected();
}

void BrowserPanel::selectedRowsChanged (int row)
{
    if (row >= 0 && row < (int) items.size())
    {
        const auto& e = items[(size_t) row];
        infoLabel.setText (str (e.name) + (e.isFolder ? juce::String() : "   " + sizeString (e.sizeBytes)),
                           juce::dontSendNotification);
    }
    updateButtons();
}

const BrowserEntry* BrowserPanel::selectedEntry() const
{
    const int row = list.getSelectedRow();
    return (row >= 0 && row < (int) items.size()) ? &items[(size_t) row] : nullptr;
}

// ------------------------------------------------------------------ actions
void BrowserPanel::loadSelected()
{
    const auto* e = selectedEntry();
    if (e == nullptr || e->isFolder) return;
    proc.loadSampleAsync (target, toFile (e->path));
    model.pushRecent (e->path);
    close();
}

void BrowserPanel::togglePreview()
{
    if (proc.isPreviewing()) { proc.stopPreview(); }
    else if (const auto* e = selectedEntry(); e != nullptr && ! e->isFolder) proc.previewFile (toFile (e->path));
    updateButtons();
}

void BrowserPanel::toggleFavourite()
{
    // favourite the selected item, or the current folder if nothing is selected
    if (const auto* e = selectedEntry()) model.toggleFavourite (e->path);
    else if (mode == Mode::Folder && ! model.currentDir().empty()) model.toggleFavourite (model.currentDir());
    proc.saveBrowserPlaces();
    if (mode == Mode::Favourites) favsBtn.triggerClick();
    list.repaint();
    updateButtons();
}

void BrowserPanel::setTarget (int t)
{
    target = juce::jlimit (0, 3, t);
    for (int i = 0; i < 4; ++i) targetBtns[(size_t) i].setToggleState (i == target, juce::dontSendNotification);
}

void BrowserPanel::updateButtons()
{
    const auto* e = selectedEntry();
    const bool isFile = e != nullptr && ! e->isFolder;
    loadBtn.setEnabled (isFile);
    previewBtn.setEnabled (isFile || proc.isPreviewing());
    previewBtn.setButtonText (proc.isPreviewing() ? "Stop" : "Preview");
    upBtn.setEnabled (mode != Mode::Folder || model.canGoUp());
    backBtn.setEnabled (mode != Mode::Folder || model.canGoBack());

    const fs::path favTarget = e != nullptr ? e->path : model.currentDir();
    favBtn.setButtonText (! favTarget.empty() && model.isFavourite (favTarget) ? "- Fav" : "+ Fav");
}

// ------------------------------------------------------------------- search
void BrowserPanel::timerCallback()
{
    stopTimer();
    startSearch();
}

void BrowserPanel::startSearch()
{
    cancelSearch();
    const auto q = searchBox.getText().trim();
    if (q.isEmpty()) { showCurrentFolder(); return; }

    auto root = model.currentDir().empty() ? fs::path() : model.currentRoot();
    if (root.empty()) return;

    pathLabel.setText ("Searching " + str (model.displayPath (root)) + " for \"" + q + "\"...", juce::dontSendNotification);
    searchJob = std::make_unique<SearchJob> (*this, root, q.toStdString(), ++searchGeneration);
    searchJob->startThread();
}

void BrowserPanel::cancelSearch()
{
    stopTimer();
    ++searchGeneration;
    searchJob.reset();   // destructor cancels and joins
}

void BrowserPanel::searchFinished (int generation, std::vector<BrowserEntry> results)
{
    if (generation != searchGeneration) return;
    const auto title = juce::String ((int) results.size()) + " results for \"" + searchBox.getText().trim() + "\"";
    showList (Mode::Search, std::move (results), title);
}

// ------------------------------------------------------------------- layout
bool BrowserPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey)    { close(); return true; }
    if (k == juce::KeyPress::backspaceKey) { goUp(); return true; }
    if (k == juce::KeyPress::spaceKey)     { togglePreview(); return true; }
    return false;
}

void BrowserPanel::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);
    g.setColour (Theme::panel.brighter (0.05f));
    g.fillRect (getLocalBounds().removeFromLeft (170));
    g.setColour (Theme::textDim);
    g.setFont (Theme::font (12.0f, true));
    g.drawText ("DRIVES", 12, 56, 150, 18, juce::Justification::centredLeft);
}

void BrowserPanel::resized()
{
    auto r = getLocalBounds();

    // top bar
    auto top = r.removeFromTop (52).reduced (8);
    closeBtn.setBounds (top.removeFromRight (80));
    top.removeFromRight (8);
    searchBox.setBounds (top.removeFromRight (juce::jmin (300, top.getWidth() / 3)));
    top.removeFromRight (8);
    backBtn.setBounds (top.removeFromLeft (70));
    top.removeFromLeft (6);
    upBtn.setBounds (top.removeFromLeft (70));
    top.removeFromLeft (10);
    pathLabel.setBounds (top);

    // bottom bar
    auto bottom = r.removeFromBottom (60).reduced (8);
    loadBtn.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (8);
    for (int i = 3; i >= 0; --i) { targetBtns[(size_t) i].setBounds (bottom.removeFromRight (44)); bottom.removeFromRight (4); }
    targetLabel.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (8);
    previewBtn.setBounds (bottom.removeFromLeft (90));
    bottom.removeFromLeft (6);
    favBtn.setBounds (bottom.removeFromLeft (76));
    bottom.removeFromLeft (8);
    autoPreview.setBounds (bottom.removeFromLeft (130));
    infoLabel.setBounds (bottom);

    // left: drives + places
    auto side = r.removeFromLeft (170).reduced (8);
    side.removeFromTop (24);
    for (auto* b : driveButtons) { b->setBounds (side.removeFromTop (40)); side.removeFromTop (4); }
    side.removeFromTop (12);
    favsBtn.setBounds (side.removeFromTop (40));    side.removeFromTop (4);
    recentBtn.setBounds (side.removeFromTop (40));  side.removeFromTop (12);
    refreshBtn.setBounds (side.removeFromTop (34)); side.removeFromTop (4);
    showAllBtn.setBounds (side.removeFromTop (30));

    list.setBounds (r.reduced (6, 0));
}
