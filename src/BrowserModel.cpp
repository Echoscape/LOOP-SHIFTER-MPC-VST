#include "BrowserModel.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

namespace echoscape
{

static fs::path normDir (const fs::path& p)
{
    auto n = p.lexically_normal();
    if (! n.has_filename() && n != n.root_path()) n = n.parent_path();
    return n;
}

static std::string toLower (std::string s)
{
    for (auto& c : s) c = (char) std::tolower ((unsigned char) c);
    return s;
}

BrowserModel::BrowserModel()
{
    // MPC standalone mounts every drive under /media. /run/media and /mnt
    // cover desktop Linux; the home folder helps when testing on a computer.
    configureDrives ({ "/media", "/run/media", "/Volumes" }, {}, true);
}

// ---------------------------------------------------------------- file types
const std::vector<std::string>& BrowserModel::audioExtensions()
{
    static const std::vector<std::string> exts { ".wav" };   // Loop Shifter loads WAV only
    return exts;
}

bool BrowserModel::isAudioFile (const fs::path& p)
{
    const auto ext = toLower (p.extension().string());
    const auto& exts = audioExtensions();
    return std::find (exts.begin(), exts.end(), ext) != exts.end();
}

// -------------------------------------------------------------------- drives
void BrowserModel::configureDrives (std::vector<fs::path> bases, std::vector<fs::path> extras, bool home)
{
    mountBases = std::move (bases);
    extraRoots = std::move (extras);
    includeHome = home;
    refreshDrives();
}

std::string BrowserModel::labelForDrive (const fs::path& p)
{
    const auto name = p.filename().string();
    // MPC internal storage mount names (MPC OS). Anything else keeps its
    // volume label, which is what the MPC's own browser shows too.
    if (name == "az01-internal")    return "Internal";
    if (name == "az01-internal-sd") return "Internal SD";
    return name.empty() ? p.string() : name;
}

void BrowserModel::refreshDrives()
{
    driveList.clear();
    std::set<std::string> seen;

    auto add = [&] (const fs::path& p, std::string label)
    {
        std::error_code ec;
        if (! fs::is_directory (p, ec)) return;
        auto key = fs::weakly_canonical (p, ec).string();
        if (ec || key.empty()) key = p.lexically_normal().string();
        if (! seen.insert (key).second) return;
        driveList.push_back ({ normDir (p), label.empty() ? labelForDrive (normDir (p)) : std::move (label) });
    };

    for (auto& r : extraRoots) add (r, {});

    std::vector<DriveInfo> mounted;
    for (auto& base : mountBases)
    {
        std::error_code ec;
        if (! fs::is_directory (base, ec)) continue;
        for (fs::directory_iterator it (base, fs::directory_options::skip_permission_denied, ec), end;
             ! ec && it != end; it.increment (ec))
        {
            const auto name = it->path().filename().string();
            if (name.empty() || name[0] == '.') continue;
            std::error_code ec2;
            if (it->is_directory (ec2)) mounted.push_back ({ it->path(), labelForDrive (it->path()) });
        }
    }

    // Internal storage first, then everything else alphabetically.
    std::sort (mounted.begin(), mounted.end(), [] (const DriveInfo& a, const DriveInfo& b)
    {
        const bool ai = a.label.rfind ("Internal", 0) == 0, bi = b.label.rfind ("Internal", 0) == 0;
        if (ai != bi) return ai;
        return naturalCompare (a.label, b.label) < 0;
    });
    for (auto& d : mounted) add (d.path, d.label);

    if (includeHome)
    {
        const char* h = std::getenv ("HOME");
        if (h == nullptr || *h == 0) h = std::getenv ("USERPROFILE");   // Windows
        if (h != nullptr && *h != 0) add (fs::path (h), "Home");
    }
}

// ---------------------------------------------------------------- navigation
bool BrowserModel::isUnder (const fs::path& p, const fs::path& root)
{
    const auto rel = p.lexically_normal().lexically_relative (root.lexically_normal());
    if (rel.empty()) return false;
    return *rel.begin() != "..";
}

fs::path BrowserModel::currentRoot() const
{
    fs::path best;
    for (auto& d : driveList)
        if (isUnder (current, d.path) && d.path.lexically_normal().string().size() > best.string().size())
            best = d.path.lexically_normal();
    return best.empty() ? current.root_path() : best;
}

bool BrowserModel::open (const fs::path& dir)
{
    std::error_code ec;
    if (! fs::is_directory (dir, ec)) return false;
    auto target = dir.lexically_normal();
    if (! target.has_filename() && target != target.root_path())
        target = target.parent_path();   // strip trailing slash
    if (! current.empty() && current != target) history.push_back (current);
    if (history.size() > 100) history.erase (history.begin());
    current = target;
    last = current;
    refresh();
    return true;
}

bool BrowserModel::canGoUp() const
{
    if (current.empty()) return false;
    return current.lexically_normal() != currentRoot().lexically_normal() && current.has_parent_path()
           && current != current.root_path();
}

bool BrowserModel::goUp()
{
    if (! canGoUp()) return false;
    return open (current.parent_path());
}

bool BrowserModel::goBack()
{
    while (! history.empty())
    {
        auto prev = history.back();
        history.pop_back();
        std::error_code ec;
        if (fs::is_directory (prev, ec))
        {
            current = prev;
            last = current;
            refresh();
            return true;
        }
    }
    return false;
}

void BrowserModel::refresh()
{
    list.clear();
    std::error_code ec;
    for (fs::directory_iterator it (current, fs::directory_options::skip_permission_denied, ec), end;
         ! ec && it != end; it.increment (ec))
    {
        BrowserEntry e;
        e.path = it->path();
        e.name = e.path.filename().string();
        if (e.name.empty() || e.name[0] == '.') continue;   // hidden / system files

        std::error_code ec2;
        if (it->is_directory (ec2))
        {
            e.isFolder = true;
        }
        else
        {
            if (! showAll && ! isAudioFile (e.path)) continue;
            e.sizeBytes = it->file_size (ec2);
            if (ec2) e.sizeBytes = 0;
        }
        list.push_back (std::move (e));
    }

    std::sort (list.begin(), list.end(), [] (const BrowserEntry& a, const BrowserEntry& b)
    {
        if (a.isFolder != b.isFolder) return a.isFolder;
        return naturalCompare (a.name, b.name) < 0;
    });
}

std::string BrowserModel::displayPath (const fs::path& p) const
{
    for (auto& d : driveList)
    {
        if (p.lexically_normal() == d.path.lexically_normal()) return d.label;
        if (isUnder (p, d.path))
        {
            std::string out = d.label;
            for (const auto& part : p.lexically_normal().lexically_relative (d.path.lexically_normal()))
                if (! part.empty() && part != ".") out += " / " + part.string();
            return out;
        }
    }
    return p.string();
}

// -------------------------------------------------------------------- search
std::vector<BrowserEntry> BrowserModel::searchUnder (const fs::path& root, const std::string& query,
                                                     const std::atomic<bool>* cancel,
                                                     std::size_t maxResults, int maxDepth)
{
    std::vector<BrowserEntry> results;
    std::vector<std::string> words;
    {
        std::istringstream ss (toLower (query));
        std::string w;
        while (ss >> w) words.push_back (w);
    }
    if (words.empty()) return results;

    std::error_code ec;
    fs::recursive_directory_iterator it (root, fs::directory_options::skip_permission_denied, ec), end;
    for (; ! ec && it != end; it.increment (ec))
    {
        if (cancel != nullptr && cancel->load (std::memory_order_relaxed)) break;

        const auto name = it->path().filename().string();
        std::error_code ec2;
        const bool isDir = it->is_directory (ec2);

        if (name.empty() || name[0] == '.')
        {
            if (isDir) it.disable_recursion_pending();
            continue;
        }
        if (isDir && it.depth() >= maxDepth) it.disable_recursion_pending();
        if (! isDir && ! isAudioFile (it->path())) continue;

        const auto lname = toLower (name);
        bool match = true;
        for (auto& w : words)
            if (lname.find (w) == std::string::npos) { match = false; break; }
        if (! match) continue;

        BrowserEntry e;
        e.path = it->path();
        e.name = name;
        e.isFolder = isDir;
        if (! isDir) { e.sizeBytes = it->file_size (ec2); if (ec2) e.sizeBytes = 0; }
        results.push_back (std::move (e));
        if (results.size() >= maxResults) break;
    }

    std::sort (results.begin(), results.end(), [] (const BrowserEntry& a, const BrowserEntry& b)
    {
        if (a.isFolder != b.isFolder) return a.isFolder;
        return naturalCompare (a.name, b.name) < 0;
    });
    return results;
}

// -------------------------------------------------------------------- places
void BrowserModel::toggleFavourite (const fs::path& p)
{
    const auto n = p.lexically_normal();
    auto it = std::find (favs.begin(), favs.end(), n);
    if (it != favs.end()) favs.erase (it);
    else favs.push_back (n);
}

bool BrowserModel::isFavourite (const fs::path& p) const
{
    return std::find (favs.begin(), favs.end(), p.lexically_normal()) != favs.end();
}

void BrowserModel::pushRecent (const fs::path& file)
{
    const auto n = file.lexically_normal();
    recent.erase (std::remove (recent.begin(), recent.end(), n), recent.end());
    recent.insert (recent.begin(), n);
    if (recent.size() > kMaxRecents) recent.resize (kMaxRecents);
}

std::vector<BrowserEntry> BrowserModel::entriesFor (const std::vector<fs::path>& paths)
{
    std::vector<BrowserEntry> out;
    for (auto& p : paths)
    {
        std::error_code ec;
        if (! fs::exists (p, ec)) continue;
        BrowserEntry e;
        e.path = p;
        e.name = p.filename().string();
        e.isFolder = fs::is_directory (p, ec);
        if (! e.isFolder) { e.sizeBytes = fs::file_size (p, ec); if (ec) e.sizeBytes = 0; }
        out.push_back (std::move (e));
    }
    return out;
}

bool BrowserModel::loadPlaces (const fs::path& file)
{
    std::ifstream in (file);
    if (! in) return false;
    favs.clear(); recent.clear();
    std::string line;
    while (std::getline (in, line))
    {
        const auto tab = line.find ('\t');
        if (tab == std::string::npos) continue;
        const auto key = line.substr (0, tab);
        const fs::path value = line.substr (tab + 1);
        if (key == "fav")         favs.push_back (value);
        else if (key == "recent") { if (recent.size() < kMaxRecents) recent.push_back (value); }
        else if (key == "last")   last = value;
    }
    return true;
}

bool BrowserModel::savePlaces (const fs::path& file) const
{
    std::error_code ec;
    if (file.has_parent_path()) fs::create_directories (file.parent_path(), ec);
    std::ofstream out (file, std::ios::trunc);
    if (! out) return false;
    for (auto& f : favs)   out << "fav\t" << f.string() << '\n';
    for (auto& r : recent) out << "recent\t" << r.string() << '\n';
    if (! last.empty())    out << "last\t" << last.string() << '\n';
    return (bool) out;
}

// ------------------------------------------------------------------- helpers
int BrowserModel::naturalCompare (const std::string& a, const std::string& b)
{
    std::size_t i = 0, j = 0;
    while (i < a.size() && j < b.size())
    {
        const auto ca = (unsigned char) a[i], cb = (unsigned char) b[j];
        if (std::isdigit (ca) && std::isdigit (cb))
        {
            std::size_t i2 = i; while (i2 < a.size() && a[i2] == '0') ++i2;
            std::size_t j2 = j; while (j2 < b.size() && b[j2] == '0') ++j2;
            std::size_t ie = i2; while (ie < a.size() && std::isdigit ((unsigned char) a[ie])) ++ie;
            std::size_t je = j2; while (je < b.size() && std::isdigit ((unsigned char) b[je])) ++je;
            const auto la = ie - i2, lb = je - j2;
            if (la != lb) return la < lb ? -1 : 1;
            if (const int c = a.compare (i2, la, b, j2, lb)) return c < 0 ? -1 : 1;
            i = ie; j = je;
        }
        else
        {
            const int la = std::tolower (ca), lb = std::tolower (cb);
            if (la != lb) return la < lb ? -1 : 1;
            ++i; ++j;
        }
    }
    if (i < a.size()) return 1;
    if (j < b.size()) return -1;
    return 0;
}

} // namespace echoscape
