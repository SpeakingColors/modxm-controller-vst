// The one shared data folder on Linux and the one-time copy from the old places. No JUCE.
#include "../src/Studio87Data.h"
#include <iostream>
#include <thread>
using namespace s87;
static int fails = 0, checks = 0; static void ok(bool b, const std::string& s) { ++checks; if (!b) { ++fails; std::cout << "FAIL " << s << "\n"; } }
static void put(const fs::path& p, const std::string& t, int ageSeconds = 0) { fs::create_directories(p.parent_path()); std::ofstream(p) << t; if (ageSeconds) fs::last_write_time(p, fs::last_write_time(p) - std::chrono::seconds(ageSeconds)); }
static std::string get(const fs::path& p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }
int main()
{
    const fs::path H = "/home/u", D = H / ".local/share", T = D / "Studio 87";
    const auto info = [](const std::string& f) { return "[Application]\nname=com.bitwig.BitwigStudio\n\n[Context]\nshared=network;ipc;\nfilesystems=" + f + "\n\n[Session Bus Policy]\nfilesystems=home;\n"; };
    ok(filesystems(info("xdg-run/pipewire-0;host;")) == std::vector<std::string>({ "xdg-run/pipewire-0", "host" }), "the list is read from [Context] only");
    ok(filesystems("[Other]\nfilesystems=home;\n").empty() && filesystems("").empty(), "no [Context], no list");
    const auto r = [&](const std::string& f) { return reaches(filesystems(info(f)), H, D, T); };
    ok(r("xdg-run/pipewire-0;host;"), "Bitwig: host"); ok(r("home;"), "Reaper and Ardour: home"); ok(r("xdg-data;") && r("xdg-data/Studio 87:create;") && r("~/.local/share/Studio 87;") && r("/home/u/.local;") && r("xdg-data:rw;"), "narrower grants");
    ok(!r("xdg-run/pipewire-0;xdg-music;") && !r("") && !r("xdg-data/Studio 88;") && !r("xdg-database;") && !r("/home/u2;") && !r("host-os;host-etc;"), "no grant");
    ok(!r("home:ro;") && !r("host:ro;") && !r("host;!home;") && !r("home;!xdg-data;") && !r("home;xdg-data/Studio 87:ro;"), "read only or denied is a no");
    const auto env = [](std::map<std::string, std::string> m) { return [m](const char* k) { const auto i = m.find(k); return i == m.end() ? std::string() : i->second; }; };
    { const auto p = place(env({ { "HOME", "/home/u" } }), false, ""); ok(p.shared && p.root == T && p.old == std::vector<fs::path>({ H / ".config/Studio 87" }), "a native DAW"); }
    { const auto p = place(env({ { "HOME", "/home/u" }, { "XDG_DATA_HOME", "/d" }, { "XDG_CONFIG_HOME", "/c" } }), false, ""); ok(p.root == "/d/Studio 87" && p.old[0] == "/c/Studio 87", "own XDG folders are kept"); }
    const std::map<std::string, std::string> box = { { "HOME", "/home/u" }, { "XDG_DATA_HOME", "/home/u/.var/app/x/data" }, { "XDG_CONFIG_HOME", "/home/u/.var/app/x/config" } };
    { const auto p = place(env(box), true, info("host;")); ok(p.shared && p.root == T && p.old == std::vector<fs::path>({ H / ".config/Studio 87", H / ".var/app/x/config/Studio 87", H / ".var/app/x/data/Studio 87" }), "a Flatpak DAW that may use the home folder"); }
    { auto b = box; b["HOST_XDG_DATA_HOME"] = "/big/data"; const auto p = place(env(b), true, info("host;")); ok(!p.shared && p.root == H / ".var/app/x/data/Studio 87", "the user's data folder is elsewhere and not granted");
      const auto q = place(env(b), true, info("host;/big;")); ok(q.shared && q.root == "/big/data/Studio 87", "and granted"); }
    { const auto p = place(env(box), true, info("xdg-music;")); ok(!p.shared && p.root == H / ".var/app/x/data/Studio 87" && p.old == std::vector<fs::path>({ H / ".var/app/x/config/Studio 87" }), "a closed Flatpak keeps its private folder"); }
    ok(place(env({}), false, "").root.empty() && place(env({ { "HOME", "relative" } }), true, "").root.empty(), "no home folder: the caller keeps the old place");

    const fs::path t = fs::temp_directory_path() / ("s87data" + std::to_string(std::hash<std::thread::id>()(std::this_thread::get_id()))); fs::remove_all(t); const fs::path a = t / "old/P", b = t / "new/P";
    put(a / "one.txt", "1"); put(a / "library/My Patches/x.syx", "old-x", 100); put(a / "both.txt", "newer-old"); put(b / "both.txt", "stale", 500); put(b / "library/My Patches/x.syx", "newer-new"); put(b / "mine.txt", "m");
    ok(bringOver(a, b) == 2, "copies what is missing or newer"); ok(get(b / "one.txt") == "1" && get(b / "both.txt") == "newer-old" && get(b / "library/My Patches/x.syx") == "newer-new" && get(b / "mine.txt") == "m", "the newer file wins, nothing else is touched");
    ok(fs::exists(a / "one.txt") && fs::exists(a / kMarker) && get(a / kMarker).find(b.string()) != std::string::npos, "the old folder stays, with a note");
    ok(fs::last_write_time(b / "one.txt") == fs::last_write_time(a / "one.txt"), "file times are kept");
    fs::remove(b / "one.txt"); put(a / "later.txt", "l"); ok(bringOver(a, b) == 0 && !fs::exists(b / "one.txt") && !fs::exists(b / "later.txt"), "only once: a file deleted later does not come back");
    ok(bringOver(t / "nothing", b) == 0 && bringOver(b, b) == 0 && !fs::exists(b / kMarker), "no old folder, or the same folder: nothing happens");
    fs::create_directories(t / "o2/P/sub"); put(t / "o2/P/sub/f", "f"); fs::create_symlink("/etc/hostname", t / "o2/P/link"); ok(bringOver(t / "o2/P", t / "n2/P") == 1 && !fs::exists(t / "n2/P/link"), "links are not followed");
    fs::remove_all(t); std::cout << checks << " checks, " << fails << " failed\n"; return fails != 0;
}
