// Where a Studio 87 plugin keeps the user's files on Linux: ONE folder for every DAW, <data home>/Studio 87/<Product>.
// A DAW that runs as a Flatpak gives its plugins private folders (~/.var/app/<DAW id>/...), so every such DAW had its own
// copy of the libraries. When the DAW may write the user's real data folder (Bitwig, Reaper and Ardour from Flathub may),
// that folder is used instead, and what an older version left in the old places is copied over once (the newer file wins,
// nothing is deleted). Pure C++17, no JUCE: tests/test_data.cpp.
#pragma once
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>
#include <cstdlib>

namespace s87
{
namespace fs = std::filesystem;
inline const char* const kMarker = "copied to the shared folder.txt";

// The folders a Flatpak app may use, from the [Context] part of /.flatpak-info.
inline std::vector<std::string> filesystems(const std::string& info)
{
    std::vector<std::string> out; std::istringstream in(info); std::string line; bool ctx = false;
    while (std::getline(in, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line[0] == '[') { ctx = line == "[Context]"; continue; }
        if (!ctx || line.rfind("filesystems=", 0) != 0) continue;
        std::istringstream l(line.substr(12)); std::string e; while (std::getline(l, e, ';')) if (!e.empty()) out.push_back(e);
    }
    return out;
}

// May the app write `target`? Only a plain yes counts: read-only access or a denial anywhere above it means no.
inline bool reaches(const std::vector<std::string>& list, const fs::path& home, const fs::path& dataHome, const fs::path& target)
{
    const auto under = [](const fs::path& a, const fs::path& top) { const auto r = a.lexically_normal().lexically_relative(top.lexically_normal()); return !r.empty() && *r.begin() != ".."; };
    bool yes = false;
    for (std::string e : list)
    {
        const bool no = e[0] == '!';
        if (no) e.erase(0, 1);
        std::string mode;
        if (const auto c = e.rfind(':'); c != std::string::npos) { const auto m = e.substr(c + 1); if (m == "ro" || m == "rw" || m == "create") { mode = m; e.erase(c); } }
        bool covers = false;
        if (e == "host" || e == "home") covers = under(target, home);
        else if (e.rfind("xdg-data", 0) == 0 && (e.size() == 8 || e[8] == '/')) covers = under(target, e.size() > 9 ? dataHome / e.substr(9) : dataHome);
        else if (e.rfind("~/", 0) == 0) covers = under(target, home / e.substr(2));
        else if (!e.empty() && e[0] == '/') covers = under(target, e);
        if (!covers) continue;
        if (no || mode == "ro") return false;
        yes = true;
    }
    return yes;
}

struct Place { fs::path root; bool shared = false; std::vector<fs::path> old; };   // root is ".../Studio 87"

// get: an environment variable or "". flatpak: the text of /.flatpak-info, empty outside a Flatpak.
inline Place place(const std::function<std::string(const char*)>& get, bool inFlatpak, const std::string& flatpak)
{
    Place p; const std::string h = get("HOME");
    if (h.empty() || h[0] != '/') return p;
    const fs::path home = h, S = "Studio 87";
    const auto dir = [&](const char* k, const char* def) { const auto v = get(k); return !v.empty() && v[0] == '/' ? fs::path(v) : home / def; };
    const fs::path data = dir("XDG_DATA_HOME", ".local/share"), conf = dir("XDG_CONFIG_HOME", ".config");
    if (!inFlatpak) { p.root = data / S; p.shared = true; p.old = { conf / S }; return p; }
    const fs::path hostData = dir("HOST_XDG_DATA_HOME", ".local/share"), hostConf = dir("HOST_XDG_CONFIG_HOME", ".config");
    if (reaches(filesystems(flatpak), home, hostData, hostData / S)) { p.root = hostData / S; p.shared = true; p.old = { hostConf / S, conf / S, data / S }; }
    else { p.root = data / S; p.old = { conf / S }; }
    return p;
}

// Copies what is missing or newer from `from` to `to`, once: a note in `from` says it was done. Returns the number of files copied, -1 after an error.
inline int bringOver(const fs::path& from, const fs::path& to)
{
    std::error_code ec;
    if (!fs::is_directory(from, ec) || fs::exists(from / kMarker, ec)) return 0;
    if (fs::exists(to, ec) && fs::equivalent(from, to, ec)) return 0;
    int n = 0; bool bad = false;
    for (fs::recursive_directory_iterator it(from, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code e;
        if (it->is_symlink(e) || !it->is_regular_file(e)) continue;
        const fs::path dst = to / it->path().lexically_relative(from); const auto t = fs::last_write_time(it->path(), e);
        if (e) { bad = true; continue; }
        std::error_code x; const bool there = fs::exists(dst, x);
        if (there && !(t > fs::last_write_time(dst, x))) continue;
        fs::create_directories(dst.parent_path(), e); fs::copy_file(it->path(), dst, fs::copy_options::overwrite_existing, e);
        if (e) { bad = true; continue; }
        fs::last_write_time(dst, t, e); ++n;
    }
    if (ec || bad) return -1;
    std::ofstream(from / kMarker) << "The files of this folder were copied to\n" << to.string() << "\nwhere every DAW finds them. This folder is not used any more and can be deleted.\n";
    return n;
}

// The folder of one product, e.g. productDir("MX400"). Empty when the home folder is unknown: use the old place then.
inline fs::path productDir(const std::string& product)
{
    static std::mutex m; static std::map<std::string, fs::path> known; std::lock_guard<std::mutex> l(m);
    if (const auto i = known.find(product); i != known.end()) return i->second;
    std::error_code ec; const bool fp = fs::exists("/.flatpak-info", ec); std::string info;
    if (fp) { std::ifstream f("/.flatpak-info"); std::stringstream s; s << f.rdbuf(); info = s.str(); }
    const Place p = place([](const char* k) { const char* v = std::getenv(k); return std::string(v ? v : ""); }, fp, info);
    fs::path d;
    if (!p.root.empty()) { d = p.root / product; for (auto& o : p.old) bringOver(o / product, d); }
    return known[product] = d;
}
}
