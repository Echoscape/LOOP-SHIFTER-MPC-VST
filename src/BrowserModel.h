// ECHOSCAPE Loop Shifter - MPC-style file browser model.
// Pure C++17 (no JUCE) so it can be unit-tested on any machine.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace echoscape
{
namespace fs = std::filesystem;

struct BrowserEntry
{
    fs::path path;
    std::string name;
    bool isFolder = false;
    std::uintmax_t sizeBytes = 0;
};

struct DriveInfo
{
    fs::path path;
    std::string label;
};

class BrowserModel
{
public:
    BrowserModel();

    // ---- file types -------------------------------------------------------
    static const std::vector<std::string>& audioExtensions();
    static bool isAudioFile (const fs::path& p);

    // ---- drives -----------------------------------------------------------
    // mountBases: folders whose sub-folders are drives (MPC mounts its
    // internal storage, SD cards and USB drives under /media).
    // extraRoots: folders that are always shown as drives.
    void configureDrives (std::vector<fs::path> mountBases,
                          std::vector<fs::path> extraRoots,
                          bool includeHomeFolder);
    void refreshDrives();
    const std::vector<DriveInfo>& drives() const { return driveList; }
    static std::string labelForDrive (const fs::path& p);

    // ---- navigation -------------------------------------------------------
    bool open (const fs::path& dir);     // pushes history
    bool goUp();                         // stops at the drive root
    bool goBack();
    void refresh();
    bool canGoUp() const;
    bool canGoBack() const { return ! history.empty(); }

    const fs::path& currentDir() const   { return current; }
    fs::path currentRoot() const;
    const std::vector<BrowserEntry>& entries() const { return list; }
    std::string displayPath (const fs::path& p) const;   // "Internal / Samples / Drums"

    void setShowAllFiles (bool b)        { showAll = b; }
    bool getShowAllFiles() const         { return showAll; }

    // ---- search (thread-safe, static: does not touch model state) --------
    // Every whitespace-separated word of `query` must appear in the name.
    static std::vector<BrowserEntry> searchUnder (const fs::path& root,
                                                  const std::string& query,
                                                  const std::atomic<bool>* cancel = nullptr,
                                                  std::size_t maxResults = 500,
                                                  int maxDepth = 10);

    // ---- places -----------------------------------------------------------
    void toggleFavourite (const fs::path& p);
    bool isFavourite (const fs::path& p) const;
    const std::vector<fs::path>& favourites() const { return favs; }

    void pushRecent (const fs::path& file);
    const std::vector<fs::path>& recents() const    { return recent; }

    const fs::path& lastFolder() const { return last; }

    bool loadPlaces (const fs::path& file);
    bool savePlaces (const fs::path& file) const;

    static std::vector<BrowserEntry> entriesFor (const std::vector<fs::path>& paths); // skips missing

    // ---- helpers ----------------------------------------------------------
    static int naturalCompare (const std::string& a, const std::string& b);
    static bool isUnder (const fs::path& p, const fs::path& root);

    static constexpr std::size_t kMaxRecents = 30;

private:
    std::vector<fs::path> mountBases, extraRoots;
    bool includeHome = true;
    std::vector<DriveInfo> driveList;

    fs::path current, last;
    std::vector<fs::path> history;
    std::vector<BrowserEntry> list;
    bool showAll = false;

    std::vector<fs::path> favs, recent;
};

} // namespace echoscape
