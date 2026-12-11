// MPC-style, touch-friendly file browser shown over the plugin UI.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../core/BrowserModel.h"

#include <array>
#include <functional>
#include <memory>

class LoopShifterProcessor;

class BrowserPanel : public juce::Component,
                     private juce::ListBoxModel,
                     private juce::Timer
{
public:
    explicit BrowserPanel (LoopShifterProcessor&);
    ~BrowserPanel() override;

    void openForTrack (int track);
    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    enum class Mode { Folder, Search, Favourites, Recent };
    class SearchJob;

    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override;
    void selectedRowsChanged (int row) override;

    void timerCallback() override;   // search debounce

    void rebuildDrives();
    void showFolder (const echoscape::fs::path& dir);
    void showCurrentFolder();
    void showList (Mode m, std::vector<echoscape::BrowserEntry> entries, const juce::String& title);
    void goUp();
    void goBack();
    void loadSelected();
    void togglePreview();
    void toggleFavourite();
    void setTarget (int t);
    void startSearch();
    void cancelSearch();
    void searchFinished (int generation, std::vector<echoscape::BrowserEntry> results);
    void updateButtons();
    void close();
    const echoscape::BrowserEntry* selectedEntry() const;

    LoopShifterProcessor& proc;
    echoscape::BrowserModel& model;

    Mode mode = Mode::Folder;
    std::vector<echoscape::BrowserEntry> items;
    std::vector<echoscape::DriveInfo> drives;

    juce::ListBox list { "files", this };
    juce::TextButton backBtn { "Back" }, upBtn { "Up" }, closeBtn { "Close" };
    juce::TextButton favsBtn { "Favourites" }, recentBtn { "Recent" }, refreshBtn { "Rescan" };
    juce::TextButton favBtn { "+ Fav" }, previewBtn { "Preview" }, loadBtn { "Load" };
    juce::ToggleButton autoPreview { "Auto-preview" }, showAllBtn { "All files" };
    juce::TextEditor searchBox;
    juce::Label pathLabel, infoLabel, targetLabel;
    juce::OwnedArray<juce::TextButton> driveButtons;
    std::array<juce::TextButton, 4> targetBtns;

    int target = 0;
    int searchGeneration = 0;
    std::unique_ptr<SearchJob> searchJob;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BrowserPanel)
};
