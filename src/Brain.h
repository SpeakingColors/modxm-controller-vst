// What the plugin knows and does, without a window and without JUCE: the sound being edited, undo, the messages to and from the synth,
// banks and files. The plugin gives it MIDI ports and files, the browser mockup gives it a pretend synth, the tests give it both.
#pragma once
#include <deque>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <set>
#include "ui/App.h"
namespace mx
{
// Messages waiting to go out. A newer value for the same control replaces the older one, so a fast knob never builds up a queue.
class Outbox
{
public:
    struct M { Bytes b; uint64_t key = 0; float gap = 2; };
    void push(Bytes b, uint64_t key = 0, float gap = 2) { std::lock_guard<std::mutex> l(m); if (key) { const auto it = at.find(key); if (it != at.end()) { it->second->b = std::move(b); return; } } q.push_back({ std::move(b), key, gap }); if (key) at[key] = std::prev(q.end()); }
    bool pop(M& o) { std::lock_guard<std::mutex> l(m); if (q.empty()) return false; o = std::move(q.front()); if (o.key) at.erase(o.key); q.pop_front(); return true; }
    size_t size() const { std::lock_guard<std::mutex> l(m); return q.size(); }
    void clear() { std::lock_guard<std::mutex> l(m); q.clear(); at.clear(); }
private:
    mutable std::mutex m; std::list<M> q; std::map<uint64_t, std::list<M>::iterator> at;
};
class Brain : public Host
{
public:
    using Mem = std::map<uint32_t, Bytes>;
    explicit Brain(const Data& data) : d(data), now_(data), orig(data) { kinds.assign(data.perfs.size(), -1); }
    Outbox out; bool compareOn = false, follow = true, autoread = true, notes = true, mpe = false; int device = 0, mpeBase = 0, mpeCount = 0;
    double clock = 0; std::vector<Ref> visible; bool online = false; float cpuGap = 2;

    // ---- what the platform adds ----
    virtual void moved(const Ref&, int) {} virtual void gesture(const Ref&, bool) {}
    virtual void platform(const std::string&, int, int, const std::string&) {} virtual std::string platInfo(const std::string&, int) { return {}; } virtual float platNum(const std::string&, int) { return 0; }
    virtual void saveBytes(const std::string& /*name*/, const Bytes&) {} virtual bool safety(const std::string& /*name*/, const Bytes&) { return true; } virtual void report(const std::string& /*text*/) {} virtual void keep(int /*bank*/, int /*no*/, const std::string& /*name*/, const Bytes&) {}

    // ---- Host ----
    Perf& perf() override { return now_; }
    void begin(const Ref& r) override { for (auto& h : held) if (h.first == r) return; held.push_back({ r, now_.get(r) }); gesture(r, true); }
    void set(const Ref& r, int v) override { if (!r.ok()) return; if (compareOn) { compareOn = false; } v = now_.par(r.param).clamp(v); if (now_.get(r) == v && now_.known(r)) return; now_.set(r, v); sendParam(r); stamp[key(r)] = clock; moved(r, v); }
    void end(const Ref& r) override   // one undo step per movement, also when two values moved together
    {
        for (size_t i = 0; i < held.size(); ++i) if (held[i].first == r) { const int was = held[i].second, v = now_.get(r); held.erase(held.begin() + long(i)); gesture(r, false); if (v != was) both.push_back({ r, { was, v } }); break; }
        if (!held.empty() || both.empty()) return; if (grouping) { group.insert(group.end(), both.begin(), both.end()); edited = 1; } else push({ both, nullptr, nullptr }); both.clear();
    }
    const std::vector<Sound>& sounds() override { return list; }
    void say(const std::string& s, bool bad = false) { message = s; messageBad = bad; messageAt = clock; }
    // A value moved by the DAW: the message is already on its way, only the picture changes
    void mirror(const Ref& r, int v) { v = now_.par(r.param).clamp(v); if (now_.get(r) != v || !now_.known(r)) { now_.set(r, v); stamp[key(r)] = clock; } }
    static uint64_t key(const Ref& r) { return (uint64_t(r.param) + 1) << 32 | uint64_t(r.i.p) << 24 | uint64_t(r.i.u) << 16 | uint64_t(r.i.l) << 8 | r.i.m; }
    Bytes messageFor(const Ref& r, int v) const { const auto& p = now_.par(r.param); const uint8_t b[2] = { uint8_t(p.size == 1 ? v & 127 : v >> 7 & 127), uint8_t(v & 127) }; return change(device, now_.addr(r), p.off, b, p.size); }

    std::string info(const std::string& k, int a = 0) override
    {
        if (k == "name") return now_.str("name", {}); if (k == "message") return clock - messageAt < (messageBad ? 9000 : 4500) || busyJob() ? message : std::string();
        if (k == "status") return chk.stage ? "Checking..." : job.kind == Job::Bank ? "Reading bank" : busyJob() ? "Reading..." : online ? out.size() > 60 ? "Sending..." : "Connected" : platInfo("status", a); if (k == "device") return std::to_string(device + 1); if (k == "tempo") return std::to_string(int(std::lround(tempo)));
        if (k == "scannote") return scanNote; return platInfo(k, a);
    }
    float num(const std::string& k, int a = 0) override
    {
        if (k == "undo") return float(done.size()); if (k == "redo") return float(undone.size()); if (k == "edited") return edited; if (k == "message") return messageBad; if (k == "compare") return compareOn; if (k == "online") return online ? 1.f : platNum("online", a); if (k == "solo") return float(solo >> a & 1); if (k == "opmute") return float(opMute >> a & 1); if (k == "opsolo") return float(opSolo >> a & 1);
        if (k == "asked") return clock < askedUntil; if (k == "filebank") return float(fileBank.size()); if (k == "busy") return busyJob() || chk.stage || writing || out.size() > 60; if (k == "progress") return chk.stage ? chk.progress() : job.kind == Job::Bank ? float(places.size() ? bankAt : 0) / float(std::max(size_t(1), places.size())) : sending && out.size() ? 1 - float(out.size()) / float(sending) : 0; if (k == "temposync") return tempoSync; if (k == "fav") return favs.count(info("name")) > 0; if (k == "favs") return float(favs.size()); if (k.compare(0, 6, "isfav:") == 0) return favs.count(k.substr(6)) > 0;
        if (k == "follow") return follow; if (k == "autoread") return autoread; if (k == "notes") return notes; if (k == "mpe") return mpe; if (k == "kindsknown") return float(kindsKnown); if (k == "scanning") return scanning; if (k == "scanleft") return scanLeft(); return platNum(k, a);
    }
    void cmd(const std::string& c, int a = 0, int b = 0, const std::string& s = {}) override
    {
        if (c == "group") { if (a) { ++grouping; if (grouping == 1) group.clear(); } else if (grouping > 0 && --grouping == 0 && !group.empty()) push({ group, nullptr, nullptr }); }
        else if (c == "undo") back(done, undone, true); else if (c == "redo") back(undone, done, false);
        else if (c == "solo") { solo ^= 1u << a; overlay(); } else if (c == "opmute" || c == "opsolo") { unsigned& m = c == "opmute" ? opMute : opSolo; if (b != opPart) { const int was = opPart; opPart = b; const unsigned om = opMute, os = opSolo; opMute = opSolo = 0; if (om || os) opOverlay(was); } m ^= 1u << a; opOverlay(b); }
        else if (c == "part") { opOverlayOff(); }
        else if (c == "read") read(); else if (c == "send") { sendAll(); if (complete) say("Sent to the synth"); } else if (c == "stop") { job = {}; chk = {}; writing = 0; backup = -1; out.clear(); say("Stopped"); }
        else if (c == "compare") { std::swap(now_.mem, orig.mem); compareOn = !compareOn; sendDiff(orig.mem, now_.mem); say(compareOn ? "This is the sound as it was loaded" : "Your edits are back"); }
        else if (c == "rename") { edit([&] { text("name", {}, 20, s); }); } else if (c == "partname") { edit([&] { text("pname", { uint8_t(a) }, 20, s); }); } else if (c == "knobname") { edit([&] { if (a < 0) text("kname", { 0, uint8_t(b) }, 16, s); else text("pkname", { uint8_t(a), uint8_t(b) }, 16, s); }); }
        else if (c == "copypart") edit([&] { const Perf t = now_; now_.copyPart(t, a, b); }, b); else if (c == "swappart") edit([&] { const Perf t = now_; now_.copyPart(t, a, b); now_.copyPart(t, b, a); }); else if (c == "deletepart") { edit([&] { erase(a); }, -1, true); } else if (c == "initpart") edit([&] { init(a, Engine(b)); }, a, true);
        else if (c == "copyunit" || c == "swapunit" || c == "initunit") { const int p = toInt(s); edit([&] { units(p, a, b, c[0] == 's' ? 1 : c[0] == 'i' ? 2 : 0); }); }
        else if (c == "copyseq") edit([&] { const auto from = now_.mem.find(d.blocks[size_t(d.blockByKey.at("skseq"))].addr({ 0, 0, 0, uint8_t(a) })); if (from != now_.mem.end()) { const Bytes x = from->second; now_.mem[d.blocks[size_t(d.blockByKey.at("skseq"))].addr({ 0, 0, 0, uint8_t(b) })] = x; } });
        else if (c == "mpe") { edit([&] { const Perf t = now_; for (int i = 1; i < b && a + i < 16; ++i) now_.copyPart(t, a, a + i); }, -1, true); mpe = true; mpeBase = a; mpeCount = std::min(b, 16 - a); bendRange(); say("MPE is on: each note plays its own copy of part " + std::to_string(a + 1)); }
        else if (c == "riser") { cmd("group", 1); const Ref lo = ref("p3", "Pitch Bend Range Lower", a), hi = ref("p3", "Pitch Bend Range Upper", a); begin(lo); set(lo, 16); end(lo); begin(hi); set(hi, 88); end(hi); cmd("group", 0); say("Bend wheel: down 48, up 24. Start with the wheel down, then sweep up."); }
        else if (c == "envelope") longEnvelope(a, b, s);
        else if (c == "morph") { morphX = float(a) / 1000; morphY = float(b) / 1000; if (!morphing) { morphing = true; morphBefore = std::make_shared<Mem>(now_.mem); } blend(); } else if (c == "morphend") { if (morphing) push({ {}, morphBefore, std::make_shared<Mem>(now_.mem) }); morphing = false; }
        else if (c == "morphfill") edit([&] { const Perf t = now_; for (int i = 8; i < 12; ++i) now_.copyPart(t, 0, i); }, -1, true); else if (c == "morphclear") edit([&] { for (int i = 8; i < 12; ++i) erase(i); }, -1, true);
        else if (c == "sound") play(a, s); else if (c == "scanpresets") scan(); else if (c == "loadpart") toPart(a, b & 15, b >> 4); else if (c == "step") step(a);
        else if (c == "fav") { favour(info("name")); } else if (c == "favname") favour(s);
        else if (c == "readbank") { backup = -1; writing = 0; startBank(a); } else if (c == "backup") { backup = 0; writing = 0; startBank(0); } else if (c == "check") startCheck();
        else if (c == "store") store(a, b); else if (c == "save") saveBytes(info("name"), flat(now_.dump(device, 4, 0, 0))); else if (c == "savepart") saveBytes(now_.str("pname", { uint8_t(a) }) + " (part)", flat(now_.partDump(device, a, 0)));
        else if (c == "savebank") { Bytes o; int n = 0; for (auto& e : lib) if (e.first >> 8 == a + 1) { append(o, rehead(e.second, 1, a, e.first & 127)); ++n; } if (n) saveBytes("User bank " + std::to_string(a + 1), o); else say("Read this bank from the synth first", true); }
        else if (c == "writebank") { if (!online) say("The synth is not connected", true); else if (fileBank.empty()) say("Open a bank file first", true); else { std::vector<int> at; for (auto& e : fileBank) at.push_back(e.first); writeBank = a; writing = 1; backup = -1; startBank(a, at); } }
        else if (c == "readsystem") { for (const char* k : { "sys", "seq", "tmp", "rem" }) ask(k, {}); for (int i = 0; i < 8; ++i) { ask("mtune", { 0, uint8_t(i) }); ask("mtname", { 0, uint8_t(i) }); } if (!online) say("The synth is not connected", true); }
        else if (c == "readcurve") { if (a < 0) { for (int i = 0; i < 32; ++i) { ask("curve", { 0, uint8_t(i) }); ask("cvname", { 0, uint8_t(i) }); } say(online ? "Reading the 32 user curves" : "The synth is not connected", !online); } else if (a < 32) { ask("curve", { 0, uint8_t(a) }); ask("cvname", { 0, uint8_t(a) }); } }
        else if (c == "curvename") { if (a >= 0 && a < 32) text("cvname", { 0, uint8_t(a) }, 20, s); } else if (c == "tunename") { if (a >= 0 && a < 8) text("mtname", { 0, uint8_t(a) }, 20, s); }
        else if (c == "curveshape") curveShape(a, b); else if (c == "curvecopy") curveCopy(a, b); else if (c == "saveown") saveOwn();
        else if (c == "readlive") { liveBank = a; ask4(addr4(kHeader, 7, 0x10 | a, b)); } else if (c == "liveset") ask4(addr4(kHeader, 7, 0x10 | liveBank, 0)); else if (c == "sendlive") sendLive(a, b); else if (c == "livepagename") text("lspage", { uint8_t(a) }, 20, s); else if (c == "livename") text("lsname", { uint8_t(a), 0, 0, uint8_t(b) }, 20, s); else if (c == "liveadd") liveAdd(a, b); else if (c == "liveplay") livePlay(a, b);
        else if (c == "fxtype") { fxRef.param = a; fxRef.i.p = uint8_t(b); fxAt = clock + 180; }
        else if (c == "device") device = a; else if (c == "temposync") { tempoSync = !tempoSync; sentTempo = 0; } else if (c == "toggle:follow") follow = !follow; else if (c == "toggle:autoread") autoread = !autoread; else if (c == "toggle:notes") notes = !notes; else if (c == "toggle:mpe") { mpe = !mpe; if (mpe && mpeCount < 2) { mpe = false; say("Right click a part first, then \"MPE: spread this part\"", true); } }
        else platform(c, a, b, s);
    }
    // ---- from the synth ----
    void receive(const uint8_t* m, size_t n)   // the thread that also calls tick()
    {
        if (n == 0) return; if (m[0] < 0xF0)
        {
            if ((m[0] & 0xF0) == 0xB0 && n > 2) { if (m[1] == 0) inMsb = m[2]; else if (m[1] == 32) inLsb = m[2]; } else if ((m[0] & 0xF0) == 0xC0 && n > 1) { if (clock > quietUntil) { where(inMsb, inLsb, m[1]); if (autoread) readAt = clock + 350; } } return;
        }
        const Msg k = parse(m, n); if (chk.stage) ++chk.heard; if (chk.stage == 7 ? chk.raw < 60 : chk.stage && k.kind == Msg::Bulk && (chk.raw < 4 || (!k.ok && chk.raw < 12))) { ++chk.raw; std::string t = "  raw, " + std::to_string(n) + " bytes" + (k.ok || k.kind != Msg::Bulk ? ":" : ", NOT UNDERSTOOD:"); char z[4]; for (size_t i = 0; i < n && i < 32; ++i) { std::snprintf(z, sizeof z, " %02X", m[i]); t += z; } if (n > 34) { std::snprintf(z, sizeof z, " %02X", m[n - 2]); t += std::string(" ...") + z + " F7"; } line(t); }
        if (k.kind == Msg::Bulk && k.ok) counting().extra = k.extra; if (k.kind == Msg::Bulk && !k.ok) { online = true; heard = clock; asked = 0; if (job.kind) job.broken = true; return; } if (k.kind == Msg::Other || !k.ok) return; online = true; heard = clock; asked = 0; if (k.kind == Msg::Identity) { if (chk.stage) chk.model = k.model; return; }
        const int hi = int(k.addr >> 21), lo3 = int(k.addr >> 7);
        if (k.kind == Msg::Bulk) { bulkAt = clock; if (hi == kHeader) inDump = true; else if (hi == kFooter) inDump = false; }
        if (k.kind == Msg::Bulk && hi == kHeader)
        {   // an answer that comes late, for another place than the one asked for, is left out
            const int h1 = int(k.addr >> 14 & 127); job.skip = job.kind && k.addr != job.want && (h1 < 2 || (job.kind != Job::Read && job.kind != Job::Sure)); if (job.skip) return;
            job.got.clear(); job.broken = false; job.open = true; job.head = k.addr; job.deadline = clock + 2500; job.first = clock - job.sent; if (job.kind == Job::Bank) bankWait = std::max(800.0, 3 * job.first); if (job.kind == Job::Kinds) kindWait = std::max(1500.0, 3 * job.first); return;
        }
        if (k.kind == Msg::Bulk && job.skip) { if (hi == kFooter) job.skip = false; return; }
        if (k.kind == Msg::Bulk && hi == kFooter) { if (job.open) finish(true); return; }
        if (k.kind == Msg::Bulk) { if (job.open) { Perf::add(job.got, k.addr, k.data, k.n); job.deadline = clock + 2500; } else if (!inDump) now_.write(k.addr, k.data, k.n); return; }   // the rest of a dump nobody waits for any more is not the sound in use
        if (chk.stage && checkValue(k)) return;
        // one value: ignore the echo of something that is being moved here right now
        Ref r = locate(k.addr); if (!r.ok()) return; const auto it = stamp.find(key(r)); if (it != stamp.end() && clock - it->second < 900) return; const auto& p = now_.par(r.param); if (int(k.n) < p.size) return; const int v = p.size == 1 ? k.data[0] : k.data[0] << 7 | k.data[1];
        const bool was = now_.known(r); if (was && now_.get(r) == v) return; if (compareOn) return; if (p.block == d.blockByKey.at("p1") && solo && p.name == "Mute Switch") return; if ((opMute || opSolo) && p.name == "Operator Level") return;
        now_.write(k.addr, k.data, k.n); changedByPanel = true; moved(r, v); if (p.block == d.blockByKey.at("name") && was && autoread && clock > quietUntil && !job.kind) readAt = clock + 500;
    }
    void tick(double ms)
    {
        clock += ms; if (online && asked > 6 && clock - heard > 2500) { online = false; asked = 0; }
        if (inDump && clock - bulkAt > 800) inDump = false;      // its end got lost
        if (job.held && !inDump) { job.held = false; job.sent = clock; job.deadline = clock + job.wait; ask4(job.want); }
        if (job.kind && !job.held && clock > job.deadline) { if (!job.got.empty()) finish(false); else noAnswer(); }
        if (writing == 2 && out.size() == 0 && clock > writeAt) { writing = 3; startBank(writeBank, places); }
        if (writing == 2 && out.size() > 0) writeAt = clock + 800;
        if (checkWanted && !busyJob() && !writing) startCheck(); if (chk.stage) tickCheck();
        if (readAt > 0 && clock > readAt && !busyJob() && !writing && !chk.stage) { readAt = 0; read(); } if (fxAt > 0 && clock > fxAt) { fxAt = 0; const auto& b = d.blocks[size_t(now_.par(fxRef.param).block)]; ask(b.key.c_str(), fxRef.i, 4); }
        if (scanning && !job.kind && !writing && !chk.stage && !checkWanted && readAt <= 0 && verifyAt <= 0 && out.size() == 0 && clock > quietUntil) nextKind();
        if (verifyAt > 0 && clock > verifyAt && out.size() == 0) { verifyAt = 0; start(Job::Verify, addr4(kHeader, 1, vBank, vNo), 3000); }
        if (tempoSync && std::lround(tempo) != sentTempo && tempo > 0) { sentTempo = int(std::lround(tempo)); const Ref r = ref("com2", "Tempo"); set(r, sentTempo); }
        if (out.size() == 0) sending = 0; pollLeft -= ms; if (!busyJob() && !chk.stage && out.size() < 3 && pollLeft <= 0) poll();
    }
    void setTempo(double t) { tempo = t; }
    // Sounds from files: every performance found in it. Returns how many.
    int addFile(const std::string& name, const Bytes& raw, int bank = 100, int no = -1, bool open = false, bool refresh = true)
    {
        std::vector<Mem> all; Mem cur; std::vector<uint32_t> heads; uint32_t head = 0; bool in = false; const bool smf = raw.size() > 4 && raw[0] == 'M' && raw[1] == 'T' && raw[2] == 'h';
        for (size_t i = 0; i < raw.size(); ++i) { if (raw[i] != 0xF0) continue; Bytes m { 0xF0 }; size_t j = i + 1; if (smf) { while (j < raw.size() && raw[j] >= 128) ++j; ++j; } while (j < raw.size() && raw[j] < 128 && m.size() < 20000) m.push_back(raw[j++]); if (j >= raw.size() || raw[j] != 0xF7) continue; m.push_back(0xF7); i = j; const Msg k = parse(m.data(), m.size()); if (k.kind != Msg::Bulk || !k.ok) continue; const int h = int(k.addr >> 21);
            if (h == kHeader) { cur.clear(); head = k.addr; in = true; } else if (h == kFooter) { if (!cur.empty()) { all.push_back(cur); heads.push_back(head); } cur.clear(); in = false; } else Perf::add(cur, k.addr, k.data, k.n); }
        (void) in; if (all.empty() && !cur.empty()) { all.push_back(cur); heads.push_back(0); }
        if (all.empty()) return open && loadOwn(raw) ? 1 : 0; if (open && all.size() == 1) { Perf t(d); t.mem = all[0]; int parts = 0; for (int p = 0; p < 16; ++p) parts += t.engine(p) != Engine::None; const bool whole = t.mem.count(d.blocks[size_t(d.blockByKey.at("com1"))].addr({})) > 0; if (whole) { load(all[0]); say("Loaded " + name); } else if (parts) { int to = 0; while (to < 15 && now_.engine(to) != Engine::None) ++to; int from = 0; while (t.engine(from) == Engine::None) ++from; edit([&] { now_.copyPart(t, from, to); }, to, true); say("Loaded " + name + " into part " + std::to_string(to + 1)); } return 1; }
        for (size_t i = 0; i < all.size(); ++i) { int b = bank, n = no; const int h1 = int(heads[i] >> 14 & 127), h2 = int(heads[i] >> 7 & 127), h3 = int(heads[i] & 127); if (bank == 100 && h1 == 1 && h2 < 5 && all.size() > 1) { fileBank[int(h3)] = all[i]; continue; } if (n < 0) { n = 0; while (lib.count(b << 8 | n)) ++n; } lib[b << 8 | n] = all[i]; }
        if (!fileBank.empty() && open) say("Bank file read: " + std::to_string(fileBank.size()) + " sounds. Pick the bank to write in Transfer."); if (refresh) relist(); return int(all.size());
    }
    int sendBankFile(int bank) { int n = 0;  for (auto& e : fileBank) { for (auto& m : dumpOf(e.second, 1, bank, e.first)) out.push(m, 0, cpuGap); lib[(bank + 1) << 8 | e.first] = e.second; ++n; } sending = out.size(); fileBank.clear(); relist(); return n; }
    void refreshList() { relist(); }
    void forget(int bank, int no) { lib.erase(bank << 8 | no); relist(); }
    std::set<std::string> favs; std::string favText() const { std::string s; for (auto& f : favs) s += f + "\n"; return s; }
    void favText(const std::string& s) { favs.clear(); for (auto& f : split(s, '\n')) if (!f.empty()) favs.insert(f); }
    Ref ref(const char* block, const char* name, int p = 0, int u = 0, int l = 0, int m = 0) const { Ref r; r.param = d.find(block, std::string(name)); r.i = { uint8_t(p), uint8_t(u), uint8_t(l), uint8_t(m) }; return r; }
    void read() { start(Job::Read, addr4(kHeader, 4, 0, 0), 2500); }
    bool complete = false;   // a whole sound was read or opened. Until then only single values are known, and nothing may be sent or stored as a sound
    bool lacksParts(const Mem& m) { return lacking(only(m)); }
    void load(const Mem& m, bool send = true) { complete = true; for (auto it = now_.mem.begin(); it != now_.mem.end();) if (Perf::isPerf(it->first)) it = now_.mem.erase(it); else ++it; for (auto& b : m) if (Perf::isPerf(b.first)) now_.mem[b.first] = b.second; orig.mem = now_.mem; done.clear(); undone.clear(); edited = 0; compareOn = false; solo = opMute = opSolo = 0; quietUntil = clock + 1500; if (send) sendAll(); notifyAll(); }
    virtual void notifyAll() {}
    void sendAll() { if (!complete) { say("There is no complete sound here yet. Read one from the synth first.", true); return; } for (auto& m : now_.dump(device, 4, 0, 0)) out.push(m, 0, cpuGap); sending = out.size(); quietUntil = clock + 2500; }
    Bytes state() const { return flat(now_.dump(device, 4, 0, 0)); }
    const Mem* stored(int bank, int no) const { const auto it = lib.find(bank << 8 | no); return it == lib.end() ? nullptr : &it->second; }
    static Bytes flat(const std::vector<Bytes>& v) { Bytes o; for (auto& m : v) o.insert(o.end(), m.begin(), m.end()); return o; }
    std::vector<Bytes> dumpOf(const Mem& m, int b, int c, int e) const { Perf t(d); t.mem = m; return t.dump(device, b, c, e); }
    int curBank = -1, curNo = 0;   // where the sound came from: 0 presets (curNo counts through), 1 to 5 user banks
    Ref locate(uint32_t a4) const { Ref r; const int bi = now_.blockAt(a4 >> 7); if (bi < 0) return r; const int off = int(a4 & 127); for (int id : d.blocks[size_t(bi)].params) if (now_.par(id).off == off) { r.param = id; break; } if (!r.ok()) return r; idxOf(bi, a4 >> 7, r.i); return r; }
private:
    struct Step { std::vector<std::pair<Ref, std::pair<int, int>>> v; std::shared_ptr<Mem> a, b; };
    bool busyJob() const { return job.kind && job.kind != Job::Sure && job.kind != Job::Kinds; }   // the last two run in the background and give way to everything
    struct Job { enum { None, Read, Bank, Verify, Part, Old, Check, Sure, Kinds }; int kind = 0, bank = 0, no = 0, part = 0, from = 0, tries = 0; bool open = false, broken = false, skip = false, hadPrev = false; uint32_t head = 0, want = 0; bool held = false; double deadline = 0, sent = 0, wait = 0, first = 0; Mem got, prev; } job;
    // ---- user curves and tunings: they live in the synth, not in a sound ----
    static bool isOwn(const std::string& k) { return k == "curve" || k == "cvname" || k == "mtune" || k == "mtname"; }
    void putOwn(const char* k, int off, int u, int v) { Ref r; r.param = d.find(k, off); r.i.u = uint8_t(u); if (!r.ok()) return; now_.set(r, now_.par(r.param).clamp(v)); sendParam(r); }
    void curveShape(int n, int kind)
    {
        if (n < 0 || n > 31) return; static const int y[][8] = { { 0, 146, 292, 438, 584, 730, 876, 1023 }, { 1023, 877, 731, 585, 439, 293, 147, 0 }, { 0, 21, 84, 188, 334, 522, 752, 1023 }, { 0, 271, 501, 689, 835, 939, 1002, 1023 }, { 0, 58, 209, 402, 621, 814, 965, 1023 }, { 0, 341, 682, 1023, 1023, 682, 341, 0 }, { 0, 146, 292, 438, 584, 730, 876, 1023 }, { 0, 1023, 0, 1023, 0, 1023, 0, 1023 } };
        if (kind < 0 || kind > 7) return; const bool step = kind > 5; for (int i = 0; i < 8; ++i) { putOwn("curve", 2 * i, n, step ? 128 * i : i == 7 ? 1023 : 146 * i); putOwn("curve", 16 + 2 * i, n, y[kind][i]); } putOwn("curve", 32, n, step);
    }
    void curveCopy(int from, int to) { if (from < 0 || from > 31 || to < 0 || to > 31 || from == to) return; for (int id : d.blocks[size_t(d.blockByKey.at("curve"))].params) { Ref r; r.param = id; r.i.u = uint8_t(from); putOwn("curve", now_.par(id).off, to, now_.get(r)); } text("cvname", { 0, uint8_t(to) }, 20, now_.str("cvname", { 0, uint8_t(from) })); say("Curve " + std::to_string(from + 1) + " copied to " + std::to_string(to + 1)); }
    void saveOwn()   // plain single value messages: this window reads them back, and any SysEx tool can send them
    {
        Bytes o; int n = 0; for (auto& m : now_.mem) { const int bi = now_.blockAt(m.first); if (bi < 0 || !isOwn(d.blocks[size_t(bi)].key)) continue; Ref r; idxOf(bi, m.first, r.i); ++n; for (int id : d.blocks[size_t(bi)].params) { r.param = id; const auto b = now_.changeFor(device, r); o.insert(o.end(), b.begin(), b.end()); } }
        if (!n) { say("Read the curves and tunings from the synth first", true); return; } saveBytes("User curves and tunings", o);
    }
    int loadOwn(const Bytes& raw)
    {
        int n = 0; for (size_t i = 0; i < raw.size(); ++i) { if (raw[i] != 0xF0) continue; size_t j = i + 1; while (j < raw.size() && raw[j] < 128) ++j; if (j >= raw.size() || raw[j] != 0xF7) continue; const Msg k = parse(&raw[i], j + 1 - i); i = j; if (k.kind != Msg::Change || !k.ok) continue; const Ref r = locate(k.addr); if (!r.ok()) continue; const auto& p = now_.par(r.param); if (!isOwn(d.blocks[size_t(p.block)].key) || int(k.n) != p.size) continue; const int v = p.size == 1 ? k.data[0] : k.data[0] << 7 | k.data[1]; if (p.clamp(v) != v) continue; now_.set(r, v); sendParam(r); ++n; }
        if (n) { sending = out.size(); say("User curves and tunings loaded and sent"); } return n;
    }
    void sendParam(const Ref& r) { out.push(messageFor(r, now_.get(r)), key(r), cpuGap); if (mpe && r.i.p == mpeBase && d.blocks[size_t(now_.par(r.param).block)].perPart()) for (int i = 1; i < mpeCount; ++i) { Ref q = r; q.i.p = uint8_t(mpeBase + i); now_.set(q, now_.get(r)); out.push(messageFor(q, now_.get(r)), key(q), cpuGap); } }
    void push(Step s) { edited = 1; undone.clear(); done.push_back(std::move(s)); if (done.size() > 200) done.pop_front(); }
    void back(std::deque<Step>& from, std::deque<Step>& to, bool undo)
    {
        if (from.empty()) return; const Step s = from.back(); from.pop_back(); to.push_back(s); if (s.a) { const Mem was = now_.mem; now_.mem = undo ? *s.a : *s.b; sendDiff(was, now_.mem); notifyAll(); return; }
        auto v = s.v; if (undo) std::reverse(v.begin(), v.end()); for (auto& q : v) set(q.first, undo ? q.second.first : q.second.second);
    }
    template <class F> void edit(F f, int = -1, bool = false) { auto a = std::make_shared<Mem>(now_.mem); f(); auto b = std::make_shared<Mem>(now_.mem); if (*a == *b) return; push({ {}, a, b }); sendDiff(*a, *b); notifyAll(); }
    // Sends what is different: single values where that is enough, whole parts where the kind of sound changed, everything when a part went away
    void sendDiff(const Mem& a, const Mem& b)
    {
        std::set<int> parts; bool all = false; std::map<int, int> n; const auto diff = [](const Bytes& x, const Bytes& y) { int k = 0; for (size_t i = 0; i < std::max(x.size(), y.size()); ++i) k += i >= x.size() || i >= y.size() || x[i] != y[i]; return k; };
        for (auto& m : a) if (Perf::isPerf(m.first) && !b.count(m.first)) { const int p = Perf::partOf(m.first); bool left = false; if (p >= 0) for (auto& q : b) if (Perf::partOf(q.first) == p) { left = true; break; } if (left) parts.insert(p); else all = true; }
        for (auto& m : b) { if (!Perf::isPerf(m.first)) continue; const auto it = a.find(m.first); const int p = Perf::partOf(m.first); if (it == a.end()) { if (p >= 0) parts.insert(p); else all = true; } else if (p >= 0) { n[p] += diff(it->second, m.second); if (n[p] > 160) parts.insert(p); } }
        if (all) { sendAll(); return; } for (int p : parts) for (auto& x : now_.partDump(device, p, p)) out.push(x, 0, cpuGap); if (!parts.empty()) quietUntil = clock + 1500;
        for (auto& m : b) { if (!Perf::isPerf(m.first) || parts.count(Perf::partOf(m.first))) continue; const auto it = a.find(m.first); if (it == a.end() || it->second == m.second) continue; const int bi = now_.blockAt(m.first); if (bi < 0) continue; Ref r; idxOf(bi, m.first, r.i); for (int id : d.blocks[size_t(bi)].params) { const auto& p = d.params[size_t(id)]; if (size_t(p.off + p.size) > m.second.size() || size_t(p.off + p.size) > it->second.size()) continue; if (std::equal(m.second.begin() + p.off, m.second.begin() + p.off + p.size, it->second.begin() + p.off)) continue; r.param = id; out.push(messageFor(r, now_.get(r)), key(r), cpuGap); } }
        if (out.size() > 60) sending = out.size();
    }
    void idxOf(int bi, uint32_t a, Idx& x) const
    {
        const auto& t = d.blocks[size_t(bi)].t; const int by[3] = { int(a >> 14 & 127), int(a >> 7 & 127), int(a & 127) }; for (int k = 0; k < 3; ++k) { const char h = t[k][0], g = t[k][1]; if ((h == g && h >= 'a' && !std::isxdigit(h)) || (h == 'e' && g == 'e') || (h == 'b' && g == 'b')) { x.u = uint8_t(by[k]); continue; } const auto nib = [&](char c, int v) { if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F')) return; if (c == 'p') x.p = uint8_t(v); else if (c == 'L') x.l = uint8_t(v); else if (c == 'm' || c == 'c' || c == 's') x.m = uint8_t(v); else x.u = uint8_t(v); }; nib(h, by[k] >> 4); nib(g, by[k] & 15); }
    }
    void text(const char* k, Idx i, int n, std::string s) { s.resize(size_t(n), ' '); const std::string kk = k; const bool own = kk.compare(0, 2, "ls") == 0 || kk == "cvname" || kk == "mtname"; Ref r0; r0.param = d.find(k, 0); r0.i = i; const bool was = r0.ok() && now_.known(r0); for (int j = 0; j < n; ++j) { Ref r; r.param = d.find(k, j); if (!r.ok()) return; r.i = i; int ch = (unsigned char) s[size_t(j)]; if (ch < 32 || ch > 126) ch = 32; if (now_.get(r) != ch || !was) { now_.set(r, ch); if (grouping || own) sendParam(r); } } }
    void erase(int p) { for (auto it = now_.mem.begin(); it != now_.mem.end();) if (Perf::partOf(it->first) == p) it = now_.mem.erase(it); else ++it; }
    void init(int p, Engine e)
    {
        erase(p); const char en = e == Engine::FMX ? '3' : e == Engine::ANX ? '4' : '2'; Perf t(d); for (size_t b = 0; b < d.blocks.size(); ++b) { const auto& B = d.blocks[b]; if (!B.perPart()) continue; const char c0 = B.t[0][0]; const bool dk = B.key == "dk"; const bool use = c0 == '1' || (c0 == en && (e == Engine::Drum ? dk : !dk)) || (c0 == '7' && ((B.key == "fop2" && e == Engine::FMX) || (B.key == "an2" && e == Engine::ANX))); if (!use) continue; std::set<uint32_t> seen; const int nu = dk ? 73 : c0 == '2' ? 8 : c0 == '1' ? 33 : e == Engine::ANX ? (B.t[2] == "0f" ? 2 : 3) : 8;
            for (int u = 0; u < nu; ++u) for (int l = 0; l < 4; ++l) for (int m = 0; m < 8; ++m) { Ref r; r.i = { uint8_t(p), uint8_t(u), uint8_t(l), uint8_t(m) }; const uint32_t a = B.addr(r.i); if (!seen.insert(a).second || now_.blockAt(a) != int(b) || B.params.empty()) continue; r.param = B.params[0]; now_.set(r, now_.par(r.param).def); } }
        const auto put = [&](const char* b, const char* n, int v, int u = 0) { const Ref r = ref(b, n, p, u); if (r.ok()) now_.set(r, now_.par(r.param).clamp(v)); }; put("p1", "Part Switch", 1); put("p1", "Keyboard Control Switch", 1); const std::string nm = std::string("Init ") + engineName(e); std::string s = nm; s.resize(20, ' '); for (int j = 0; j < 20; ++j) { Ref r; r.param = d.find("pname", j); r.i.p = uint8_t(p); now_.set(r, s[size_t(j)]); } if (e == Engine::AWM2) for (int u = 0; u < 8; ++u) put("e1", "Element Switch", u == 0, u); if (e == Engine::FMX) for (int u = 0; u < 8; ++u) put("fop", "Operator Level", u == 0 ? 99 : 0, u); if (e == Engine::ANX) for (int u = 0; u < 3; ++u) put("aosc", "Oscillator Out Level", u == 0 ? 255 : 0, u);
    }
    void units(int p, int a, int b, int how) { const Engine e = now_.engine(p); std::vector<const char*> k; if (e == Engine::AWM2) k = { "e1", "eosc", "eamp", "epit", "eflt" }; else if (e == Engine::Drum) k = { "dk" }; else if (e == Engine::FMX) k = { "fsw", "fop", "fop2" }; else k = { "aosw", "aosc" }; for (auto* s : k) { const auto& B = d.blocks[size_t(d.blockByKey.at(s))]; const uint32_t x = B.addr({ uint8_t(p), uint8_t(a) }), y = B.addr({ uint8_t(p), uint8_t(b) }); if (how == 2) { now_.mem.erase(x); Ref r; r.param = B.params[0]; r.i = { uint8_t(p), uint8_t(a) }; now_.set(r, now_.par(r.param).def); continue; } const auto ix = now_.mem.find(x), iy = now_.mem.find(y); if (ix == now_.mem.end()) continue; const Bytes vx = ix->second; if (how == 1 && iy != now_.mem.end()) now_.mem[x] = iy->second; now_.mem[y] = vx; } }
    // Solo and operator mute only change what the synth plays; the sound itself (and what is saved) stays as it is
    void overlay() { for (int p = 0; p < 16; ++p) if (now_.engine(p) != Engine::None) { const Ref r = ref("p1", "Mute Switch", p); out.push(messageFor(r, solo ? !(solo >> p & 1) : now_.get(r)), key(r), cpuGap); } }
    void opOverlay(int p) { const Engine e = now_.engine(p); const char* b = e == Engine::FMX ? "fop" : e == Engine::ANX ? "aosc" : e == Engine::Drum ? "dk" : "e1"; const char* n = e == Engine::FMX ? "Operator Level" : e == Engine::ANX ? "Oscillator Out Level" : e == Engine::Drum ? "Drum Key Switch" : "Element Switch"; const int c = e == Engine::ANX ? 3 : 8; for (int u = 0; u < c; ++u) { const Ref r = ref(b, n, p, u); if (!r.ok()) return; const bool off = (opMute >> u & 1) || (opSolo && !(opSolo >> u & 1)); out.push(messageFor(r, off ? 0 : now_.get(r)), key(r), cpuGap); } }
    void opOverlayOff() { if (!opMute && !opSolo) return; opMute = opSolo = 0; opOverlay(opPart); }
    void bendRange() { for (int i = 0; i < mpeCount; ++i) { set(ref("p3", "Pitch Bend Range Lower", mpeBase + i), 40); set(ref("p3", "Pitch Bend Range Upper", mpeBase + i), 88); } }
    // One long step of the Motion Sequencer (lane 4) used as a tempo synced envelope: 480 ticks are one beat, the unit stretches it to 1..16 bars
    void longEnvelope(int p, int bars, const std::string& dest)
    {
        const auto L = [&](const char* k, const char* n) { return ref(k, n, p, 0, 3); }; const int m = std::clamp(now_.get(ref("msc", "Motion Seq Select")), 0, 7); const auto Q = [&](int off) { Ref r; r.param = d.find("lseq", off); r.i = { uint8_t(p), 0, 3, uint8_t(m) }; return r; }; const auto B = [&](int off, int u) { Ref r; r.param = d.find("pbox", off); r.i = { uint8_t(p), uint8_t(u), 0, 0 }; return r; }; const auto P1 = [&](const Ref& r, int v) { if (!r.ok()) return; begin(r); set(r, v); end(r); };
        cmd("group", 1); int box = -1, spare = -1; for (int u = 0; u < 32; ++u) { const bool on = now_.known(B(0, u)) && now_.get(B(0, u)); if (on && now_.get(B(2, u)) == 21) { if (box < 0) box = u; else P1(B(0, u), 0); } else if (!on && spare < 0) spare = u; }
        if (bars < 0) { P1(L("l1", "Lane Switch"), 0); if (box >= 0) P1(B(0, box), 0); cmd("group", 0); say("The long envelope is off"); return; } if (box < 0) box = spare; const Engine en = now_.engine(p); int to = 54; if (dest == "Cutoff") to = en == Engine::AWM2 ? 85 : en == Engine::ANX ? 142 : 102; else for (auto& e : d.lists.at("box")) if (e.second.first == dest || e.second.second == dest) { to = e.first; break; }
        static const int unit[] = { 9, 11, 13, 15, 16 }; P1(ref("com1", "Motion Seq Master Switch"), 1); P1(ref("p1", "Motion Seq Part Switch", p), 1); P1(L("l1", "Lane Switch"), 1); P1(L("l1", "Lane FX Receive"), 0); P1(L("l1", "Lane Trigger Receive"), 0); P1(L("l1", "Lane Loop"), 0); P1(L("l2", "Lane Sync"), 1); P1(L("l2", "Lane Unit Multiply"), unit[std::clamp(bars, 0, 4)]); P1(L("l2", "Lane Key On Reset"), 1);
        P1(Q(0), 127); P1(Q(2), 0); P1(Q(4), 0); P1(Q(6), 0); P1(Q(8), 7); P1(Q(0x0E), 127); P1(Q(0x2E), 0); P1(Q(0x4E), 0); P1(Q(0x50), 0); P1(B(2, box), 21); P1(B(4, box), to); P1(B(6, box), 0); P1(B(8, box), 0); P1(B(14, box), 0); P1(B(16, box), 255); P1(B(0, box), 1); cmd("group", 0);
        static const char* n[] = { "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" }; say(dest + " rises over " + n[std::clamp(bars, 0, 4)] + " while you hold a note. Set how far in Control Assign (Ratio).");
    }
    void blend()
    {
        std::vector<int> src; std::vector<float> w; float sum = 0; const Engine e = now_.engine(0); for (int i = 0; i < 4; ++i) if (now_.engine(8 + i) == e && e != Engine::None) { const float x = i == 0 || i == 2 ? 0.08f : 0.92f, y = i < 2 ? 0.08f : 0.92f, q = 1 / (0.0005f + (morphX - x) * (morphX - x) + (morphY - y) * (morphY - y)); src.push_back(8 + i); w.push_back(q); sum += q; } if (src.size() < 2) return; size_t near = 0; for (size_t i = 0; i < w.size(); ++i) { w[i] /= sum; if (w[i] > w[near]) near = i; }
        std::vector<uint32_t> ad; for (auto& m : now_.mem) if (Perf::partOf(m.first) == 0) ad.push_back(m.first);
        for (uint32_t a : ad) { const int bi = now_.blockAt(a); if (bi < 0) continue; const auto& B = d.blocks[size_t(bi)]; if (B.key == "pname" || B.key == "p1" || B.key == "pkname" || B.key == "arp" || B.key == "psc" || B.key == "zone") continue; Ref r; idxOf(bi, a, r.i); const bool fx = B.key == "insa" || B.key == "insb"; if (fx) { Ref ty; ty.param = d.find(B.key, 0); int t0 = -1; bool same = true; for (int s : src) { ty.i.p = uint8_t(s); const int t = now_.get(ty); if (t0 < 0) t0 = t; same = same && t == t0; } if (!same) { for (int id : B.params) { r.param = id; Ref q = r; q.i.p = uint8_t(src[near]); setQuiet(r, now_.get(q)); } continue; } }
            for (int id : B.params) { r.param = id; const auto& p = d.params[size_t(id)]; if (p.reserved()) continue; const char f = p.fmt.empty() ? 'I' : p.fmt[0]; const bool smooth = !p.isSwitch() && (f == 'N' || f == 'P' || f == 'K' || (f == 'X' && p.off > 2) || p.fmt.compare(0, 4, "F:hz") == 0 || p.fmt.compare(0, 6, "F:time") == 0); float v = 0; if (smooth) for (size_t i = 0; i < src.size(); ++i) { Ref q = r; q.i.p = uint8_t(src[i]); v += w[i] * float(now_.get(q)); } else { Ref q = r; q.i.p = uint8_t(src[near]); v = float(now_.get(q)); } setQuiet(r, int(std::lround(v))); } }
    }
    void setQuiet(const Ref& r, int v) { v = now_.par(r.param).clamp(v); if (now_.get(r) == v) return; now_.set(r, v); stamp[key(r)] = clock; out.push(messageFor(r, v), key(r), cpuGap); }
    void ask(const char* k, Idx i, int from = 0) { const auto& B = d.blocks[size_t(d.blockByKey.at(k))]; for (int id : B.params) if (d.params[size_t(id)].off >= from && !d.params[size_t(id)].reserved()) { out.push(request(device, B.addr(i), d.params[size_t(id)].off, false), 0, cpuGap); } ++asked; askedAt = clock; }
    void ask4(uint32_t a4) { out.push(request(device, a4 >> 7, int(a4 & 127), true), 0, cpuGap); ++asked; askedAt = clock; }
    // One question at a time: while the synth is still sending a sound, the next question waits for its end.
    void askJob(double wait) { job.wait = wait; job.sent = clock; job.deadline = clock + wait; job.held = inDump; if (!job.held) ask4(job.want); }
    void start(int kind, uint32_t a4, double wait) { job = {}; job.kind = kind; job.want = a4; askJob(wait); }
    // How long every answer took, for read-log.txt in the plugin's data folder: it shows where the time goes and what did not come.
    void logRead(const char* how)
    {
        size_t bytes = 0; for (auto& b : job.got) bytes += b.second.size(); const std::string where = job.kind == Job::Kinds ? "Preset " + std::to_string(job.no + 1) : "User " + std::to_string(job.bank + 1) + " place " + std::to_string(job.no + 1);
        readLog.push_back(where + ", try " + std::to_string(job.tries + 1) + ": " + how + (job.got.empty() ? "" : ", starts after " + std::to_string(int(job.first)) + " ms, done after " + std::to_string(int(clock - job.sent)) + " ms, " + std::to_string(job.got.size()) + " blocks, " + std::to_string(bytes) + " bytes"));
        if (readLog.size() > 160) readLog.erase(readLog.begin() + 60); if (++logged % 20 == 0 || job.got.empty()) platform("readlog", 0, 0, {});
    }
public:
    bool checking() const { return chk.stage != 0; }
    std::string readText() const { std::string t = "MODX M Controller " + const_cast<Brain*>(this)->platInfo("version", 0) + ": how long the synth took to send its sounds. This file stays on your computer.\n"; for (auto& l : readLog) t += l + "\n"; return t; }
private:
    std::vector<std::string> readLog; int logged = 0; double kindWait = 5000, bulkAt = -1e9; bool inDump = false;
    void poll()
    {
        pollLeft = 25; if (!online) { pollLeft = 700; const Ref r = ref("com2", "Performance Volume"); out.push(request(device, now_.addr(r), now_.par(r.param).off, false), 0, 2); ++asked; askedAt = clock; return; } if (!follow) { if (++pollN % 40) return; }
        if (++pollN % 5 == 0) { nameAt = (nameAt + 1) % 20; Ref r; r.param = d.find("name", nameAt); out.push(request(device, now_.addr(r), nameAt, false), 0, 2); } else if (!visible.empty()) { visAt = (visAt + 1) % visible.size(); const Ref r = visible[visAt]; if (!r.ok() || !held.empty()) return; out.push(request(device, now_.addr(r), now_.par(r.param).off, false), 0, 2); } ++asked; askedAt = clock;
    }
    // Which blocks a part of this kind always has (taken from a new part of the same kind)
    const std::set<uint32_t>& expects(Engine e)
    {
        auto& x = expected[size_t(e)]; if (x.empty() && e != Engine::None) { Mem was; std::swap(was, now_.mem); init(0, e); for (auto& b : now_.mem) if (Perf::partOf(b.first) == 0) x.insert(b.first); std::swap(was, now_.mem); } return x;
    }
    // True when pieces seem to be missing. The synth may leave some out on purpose, so this only means "ask again and compare".
    bool lacking(const Mem& m)
    {
        for (const char* k : { "com1", "com2", "name" }) if (!m.count(d.blocks[size_t(d.blockByKey.at(k))].addr({}))) return true;
        Perf t(d); t.mem = m; std::set<int> has; for (auto& b : m) if (Perf::partOf(b.first) >= 0) has.insert(Perf::partOf(b.first)); if (has.empty()) return true;
        for (int p : has) { if (!m.count(d.blocks[size_t(d.blockByKey.at("p1"))].addr({ uint8_t(p) }))) return true; const Engine e = t.engine(p); if (e != Engine::None) for (uint32_t a : expects(e)) if (!m.count(a | uint32_t(p) << 14)) return true; } return false;
    }
    void again(bool useful) { Job n; n.kind = job.kind; n.bank = job.bank; n.no = job.no; n.part = job.part; n.from = job.from; n.tries = job.tries + 1; n.want = job.want; if (useful) { n.prev = std::move(job.got); n.hadPrev = true; } job = std::move(n); askJob(3500); }
    void noAnswer()
    {
        if (job.kind == Job::Kinds || job.kind == Job::Bank) logRead("no answer");
        const Job j = job; if (j.kind == Job::Sure) { job = {}; return; } if (j.kind == Job::Bank) { if (!bankGot && ++bankMiss >= 4) { job = {}; writing = 0; backup = -1; say("User " + std::to_string(j.bank + 1) + ": no answer from the synth. Nothing was changed.", true); return; } nextInBank(); return; }
        if (j.kind == Job::Kinds && j.tries >= 1) { job = {}; if (!online || ++scanMiss >= 3) { scanning = false; saveKinds(); scanNote = online ? "The synth does not send its presets. Please run Check the synth and send the report." : "The synth is not connected. The reading goes on where it stopped when you start it again."; say(scanNote, true); } else scanSkip.insert(j.no); return; } if (j.kind == Job::Check) { checkDump(false); return; } if (j.tries < 1) { again(false); job.broken = j.broken; return; } job = {};
        if (j.broken && (j.kind == Job::Read || j.kind == Job::Part)) { say("The synth answered, but the data could not be read. Please run Check the synth and send the report.", true); return; }
        if (j.kind == Job::Verify) say("The synth did not send the sound back, so it could not be checked. Turn MIDI Receive Bulk on (Utility, Settings, Advanced).", true);
        else if (j.kind == Job::Old) noOldCopy(); else say(online ? "The synth did not send the sound. Check MIDI Receive Bulk and the device number." : "The synth is not connected", true);
    }
    void finish(bool whole)
    {
        if (job.kind == Job::Check) { checkDump(whole); return; }
        bool live = false; for (auto& b : job.got) live = live || !Perf::isPerf(b.first); if (live) { if (job.broken) say("The page came in damaged. Read it again.", true); else for (auto& b : job.got) if (!Perf::isPerf(b.first)) now_.mem[b.first] = b.second; job = {}; return; }
        if ((job.kind == Job::Kinds || job.kind == Job::Bank) && !job.got.empty()) logRead(job.broken ? "damaged" : whole ? "complete" : "end missing");
        const int h1 = int(job.head >> 14 & 127), h2 = int(job.head >> 7 & 127), h3 = int(job.head & 127); if (job.got.empty()) { if (job.kind) noAnswer(); else job = {}; return; }
        if (job.kind == Job::Kinds) { if ((job.broken || !whole) && job.tries < 2) { again(false); return; } const Job j = job; job = {}; if (j.broken) { scanSkip.insert(j.no); return; } scanMiss = 0; ++scanDone; learnKind(j.no, j.got); if (scanDone % 64 == 0) saveKinds(); return; }
        const bool twice = job.kind == Job::Bank || job.kind == Job::Old || job.kind == Job::Sure, single = !job.kind && h1 == 4 && h2 == 1, odd = job.broken || !whole || (twice && !(job.hadPrev && job.prev == job.got)) || (!single && lacking(job.got));   // pieces lost on the way: ask again, and only believe what comes the same twice
        if (odd && !(job.kind && !job.broken && job.hadPrev && job.prev == job.got))
        {
            if (!job.kind) { job = {}; if (h1 == 4) read(); return; } if (job.tries < 4) { again(!job.broken); return; }
            const int k = job.kind; if (k == Job::Bank) { ++bankBad; nextInBank(); return; } job = {}; if (k == Job::Sure) return; if (k == Job::Old) { noOldCopy(); return; }
            say(k == Job::Verify ? "The answer of the synth was damaged, so the stored sound could not be checked. Read it to be sure." : "The answer of the synth was damaged every time. Your sound here was left as it is. Try another USB port or cable.", true); return;
        }
        const Job j = job; job = {};
        if (j.kind == Job::Bank) { ++bankGot; lib[(j.bank + 1) << 8 | j.no] = j.got; Perf t(d); t.mem = j.got; keep(j.bank + 1, j.no, t.str("name", {}), flat(dumpOf(j.got, 1, j.bank, j.no))); job = j; job.got.clear(); nextInBank(); return; }
        if (j.kind == Job::Old) { Perf t(d); t.mem = j.got; if (!safety("User " + std::to_string(vBank + 1) + " place " + std::to_string(vNo + 1) + " " + t.str("name", {}), flat(dumpOf(j.got, 1, vBank, vNo)))) { say("The safety copy could not be written, so nothing was stored. Is the disk full?", true); return; } doStore(); return; }
        if (j.kind == Job::Verify)
        {
            const int k = (vBank + 1) << 8 | vNo; int bad = 0; for (auto& b : toStore) { const auto it = j.got.find(b.first); bad += it == j.got.end() || it->second != b.second; } const int n = int(toStore.size()); if (bad && !storedTwice) { storedTwice = true; doStore(); return; }
            lib[k] = j.got; relist(); if (!bad) { say("Stored in User " + std::to_string(vBank + 1) + ", place " + std::to_string(vNo + 1) + ", and checked"); orig.mem = now_.mem; edited = 0; curBank = vBank + 1; curNo = vNo; keep(vBank + 1, vNo, info("name"), flat(dumpOf(j.got, 1, vBank, vNo))); }
            else say(bad * 2 > n ? "The synth did not keep the sound. Turn MIDI Receive Bulk on (Utility, Settings, Advanced)." : "Stored, but " + std::to_string(bad) + " of " + std::to_string(n) + " blocks came back different.", true); return;
        }
        if (j.kind == Job::Part) { Perf t(d); t.mem = j.got; if (t.engine(j.from) == Engine::None) { say("That sound has no part " + std::to_string(j.from + 1), true); return; } edit([&] { now_.copyPart(t, j.from, j.part); }, j.part, true); say("Loaded into part " + std::to_string(j.part + 1)); return; }
        if (j.kind == Job::Sure) { if (j.got != shown && only(now_.mem) == shown && !compareOn) load(j.got, false); shown.clear(); return; }
        if (j.kind == Job::Read || (h1 == 4 && h2 == 0 && h3 == 0)) { load(j.got, false); if (j.kind) say("Read " + info("name")); if (curBank == 0 && curNo >= 0 && size_t(curNo) < d.perfs.size() && d.perfs[size_t(curNo)].name == info("name") && kinds[size_t(curNo)] < 0) { learnKind(curNo, j.got); saveKinds(); } start(Job::Sure, addr4(kHeader, 4, 0, 0), 3000); job.prev = j.got; job.hadPrev = true; shown = j.got; return; }   // seen at once, then read once more to be sure nothing got lost
        if (h1 == 4 && h2 == 1) { Perf t(d); t.mem = j.got; now_.copyPart(t, h3, h3); notifyAll(); }
    }
    void startBank(int b, std::vector<int> at = {}) { if (!online) { writing = 0; say("The synth is not connected", true); return; } if (at.empty()) for (int i = 0; i < 128; ++i) at.push_back(i); places = std::move(at); bankAt = 0; bankGot = bankBad = bankMiss = 0; bankWait = 6000; job = {}; job.kind = Job::Bank; job.bank = b; nextInBank(); }
    void nextInBank()
    {
        const int b = job.bank; if (bankAt >= places.size()) { job = {}; relist(); bankDone(b); return; } const int n = places[bankAt++]; job = {}; job.kind = Job::Bank; job.bank = b; job.no = n; job.want = addr4(kHeader, 1, b, n);
        say((writing == 1 ? "Safety copy of User " : writing == 3 ? "Checking User " : "User ") + std::to_string(b + 1) + ", sound " + std::to_string(bankAt) + " of " + std::to_string(places.size())); askJob(bankWait); if (bankAt % 16 == 0) relist();
    }
    void bankDone(int b)
    {
        platform("readlog", 0, 0, {});
        const std::string who = "User " + std::to_string(b + 1);
        if (writing == 1)
        {
            Bytes o; for (int n : places) if (const auto* m = stored(b + 1, n)) append(o, rehead(*m, 1, b, n)); if (bankBad || (!o.empty() && !safety(who + " before it was replaced", o))) { writing = 0; say("No safety copy of " + who + " could be made, so nothing was written.", true); return; }
            written = fileBank; const int n = sendBankFile(b); writing = 2; writeAt = clock + 800; say("Writing " + std::to_string(n) + " sounds to " + who); return;
        }
        if (writing == 3) { writing = 0; int good = 0; for (auto& e : written) { const auto* m = stored(b + 1, e.first); good += m && *m == only(e.second); } const int n = int(written.size()); written.clear(); say(good == n ? std::to_string(n) + " sounds written to " + who + " and checked" : who + ": " + std::to_string(n - good) + " of " + std::to_string(n) + " sounds came back different. The old ones are in the folder Safety copies.", good != n); return; }
        int c = 0; for (auto& e : lib) c += e.first >> 8 == b + 1; say(who + ": " + std::to_string(c) + " sounds read" + (bankBad ? ", " + std::to_string(bankBad) + " came in damaged: read the bank again" : ""), bankBad > 0); if (backup >= 0 && ++backup < 5) startBank(backup); else backup = -1;
    }
    void noOldCopy() { noCopy = true; askedUntil = clock + 9000; say("The synth does not show what is stored there, so there is no safety copy. Click Store again to go on without one.", true); }
    void store(int b, int n)
    {
        if (!online) { say("The synth is not connected", true); return; } if (!complete || !now_.mem.count(d.blocks[size_t(d.blockByKey.at("com1"))].addr({}))) { say("There is no complete sound here yet. Read one from the synth first.", true); return; } if (busyJob() || writing) { say("Wait until the synth is done", true); return; }
        const auto* there = stored(b + 1, n); const bool same = b == vBank && n == vNo; if (clock >= askedUntil || !same) { vBank = b; vNo = n; noCopy = false; askedUntil = clock + 6000; Perf t(d); if (there) t.mem = *there; say(there ? "This replaces \"" + t.str("name", {}) + "\". Click once more to do it." : "This replaces what is stored there. Click once more to do it."); return; } askedUntil = 0;
        toStore = only(now_.mem); storedTwice = false; if (noCopy) { noCopy = false; doStore(); return; } say("Making a safety copy of what is there..."); start(Job::Old, addr4(kHeader, 1, b, n), 3000);
    }
    void doStore() { for (auto& m : dumpOf(toStore, 1, vBank, vNo)) out.push(m, 0, cpuGap); sending = out.size(); verifyAt = clock + 500; say("Storing..."); }

    // ---- "Check the synth": reads everything twice, asks for every value one by one, changes nothing, and writes down what it saw ----
    struct Chk { int raw = 0, heard = 0, probe = -1, stage = 0, model = -1, answered = 0, wrong = 0, range = 0, silent = 0, none = 0; double since = 0, last = 0; size_t at = 0; Mem first; std::vector<std::pair<Ref, int>> list; std::map<uint32_t, std::pair<size_t, double>> open; std::string text, bad; float progress() const { return stage < 4 ? float(stage) / 10 : stage > 4 ? 0.98f : 0.3f + 0.66f * float(at) / float(std::max(size_t(1), list.size())); } } chk;
    void line(const std::string& t) { chk.text += t + "\n"; }
    static std::string hex(uint32_t a3) { char t[16]; std::snprintf(t, sizeof t, "%02X %02X %02X", a3 >> 14 & 127, a3 >> 7 & 127, a3 & 127); return t; }
    bool checkWanted = false;   // asked for while a sound was being read: starts right after it
    void startCheck() { if (chk.stage) return; if (writing || job.kind == Job::Bank) { say("Wait until the synth is done", true); return; } if (busyJob()) { checkWanted = true; say("The check starts in a moment"); return; } checkWanted = false; chk = {}; chk.stage = 1; chk.since = clock; readAt = 0; line("MODX M Controller " + platInfo("version", 0) + ": check of the synth. Only reading, nothing was changed.\n"); line("Port: " + platInfo("port", 0)); if (!online) line("Not connected. Ports: " + platInfo("portlist", 0)); line("Device number: " + std::to_string(device + 1)); out.push(identityRequest(), 0, 5); say("Checking the synth. Please do not touch it for a minute."); }
    void tickCheck()
    {
        if (chk.stage == 1 && clock - chk.since > 1200) { line(chk.model < 0 ? "Identity: no answer" : "Identity: answered, model code " + std::to_string(chk.model)); chk.stage = 2; start(Job::Check, addr4(kHeader, 4, 0, 0), 5000); }
        if (chk.stage == 7 && (chk.probe < 0 || clock - chk.since > 1200))   // the whole sound did not come: which questions does it answer at all?
        {
            static const struct { const char* n; uint32_t a; bool bulk; } ask_[] = { { "sound, common only", addr4(kHeader, 4, 2, 0), true }, { "sound, part 1 only", addr4(kHeader, 4, 1, 0), true }, { "system", addr4(kHeader, 3, 0, 0), true }, { "user bank 1, place 1", addr4(kHeader, 1, 0, 0), true }, { "the block with the name, without a header", addr4(6, 0, 0, 0), true }, { "one letter of the name", addr4(6, 0, 0, 0), false }, { "the whole sound again", addr4(kHeader, 4, 0, 0), true } };
            if (++chk.probe >= int(std::size(ask_))) { line("Messages from the synth in all: " + std::to_string(chk.heard)); endCheck(); return; }
            const auto& q = ask_[chk.probe]; line(std::string("Asked for ") + q.n + ":"); chk.since = clock; out.push(request(device, q.a >> 7, int(q.a & 127), q.bulk), 0, cpuGap); return;
        }
        if (chk.stage != 4) return; for (auto i = chk.open.begin(); i != chk.open.end();) if (clock - i->second.second > 1500) { ++chk.silent; const Ref& r = chk.list[i->second.first].first; if (chk.silent < 40) chk.bad += "  no answer: " + d.blocks[size_t(now_.par(r.param).block)].key + " " + now_.par(r.param).name + " at " + hex(i->first >> 7) + " +" + std::to_string(i->first & 127) + "\n"; i = chk.open.erase(i); } else ++i;
        if (chk.silent > 200 && !chk.answered) { chk.at = chk.list.size(); chk.open.clear(); }
        while (chk.at < chk.list.size() && chk.open.size() < 6) { const Ref& r = chk.list[chk.at].first; const uint32_t a = now_.addr(r); const int off = now_.par(r.param).off; chk.open[a << 7 | uint32_t(off)] = { chk.at++, clock }; out.push(request(device, a, off, false), 0, 2); }
        if (chk.at >= chk.list.size() && chk.open.empty()) { line("Single values: " + std::to_string(chk.list.size()) + " asked, " + std::to_string(chk.answered) + " answered, " + std::to_string(chk.wrong) + " different from the dump, " + std::to_string(chk.range) + " outside the printed range"); chk.text += chk.bad; chk.bad.clear(); chk.stage = 5; start(Job::Check, addr4(kHeader, 1, 0, 0), 3000); }
    }
    bool checkValue(const Msg& k)
    {
        const auto i = chk.open.find(k.addr); if (i == chk.open.end()) return false; const auto& e = chk.list[i->second.first]; const auto& p = now_.par(e.first.param); ++chk.answered; const int v = int(k.n) < p.size ? -1 : p.size == 1 ? k.data[0] : k.data[0] << 7 | k.data[1]; const bool out_ = v < 0 || p.clamp(v) != v, diff = v != e.second; chk.range += out_; chk.wrong += diff;
        if ((out_ || diff) && chk.range + chk.wrong < 120) chk.bad += std::string(diff ? "  different: " : "  out of range: ") + d.blocks[size_t(p.block)].key + " " + p.name + " at " + hex(k.addr >> 7) + " +" + std::to_string(p.off) + ": dump " + std::to_string(e.second) + ", value " + std::to_string(v) + ", printed range " + std::to_string(p.lo) + " to " + std::to_string(p.hi) + "\n"; chk.open.erase(i); return true;
    }
    void checkDump(bool whole)
    {
        const Job j = job; job = {}; size_t bytes = 0; for (auto& b : j.got) bytes += b.second.size(); const std::string what = chk.stage == 2 ? "Sound in use, first reading" : chk.stage == 3 ? "Sound in use, second reading" : chk.stage == 5 ? "User bank 1, place 1" : "Preset 1";
        line(what + ": " + (j.got.empty() ? "no answer" : std::to_string(j.got.size()) + " blocks, " + std::to_string(bytes) + " bytes, " + std::to_string(int(clock - j.sent)) + " ms" + (whole ? "" : ", NO END MESSAGE") + (j.broken ? ", DAMAGED PIECES" : "") + (lacking(j.got) ? ", fewer blocks than expected" : "")));
        if (chk.stage == 2)
        {
            for (auto& b : j.got) { const int bi = now_.blockAt(b.first); if (Perf::isFile(b.first)) { const auto v = Perf::pieces(b.second); std::string t = "  Smart Morph file " + hex(b.first) + ": " + std::to_string(v.size()) + " messages, starts"; for (auto& q : v) { t += " [" + std::to_string(q.second.size()) + "]"; char z[4]; for (size_t i = 0; i < 40 && i < q.second.size(); ++i) { std::snprintf(z, sizeof z, " %02X", q.second[i]); t += z; } } line(t); } else if (bi < 0) line("  unknown block " + hex(b.first) + ", " + std::to_string(b.second.size()) + " bytes"); else if (int(b.second.size()) != d.blocks[size_t(bi)].size) line("  size of " + d.blocks[size_t(bi)].key + " at " + hex(b.first) + ": " + std::to_string(b.second.size()) + " bytes, expected " + std::to_string(d.blocks[size_t(bi)].size)); }
            Perf t(d); t.mem = j.got; for (int p = 0; p < 16; ++p) { const Engine e = t.engine(p); if (e == Engine::None) continue; int miss = 0; std::string l; for (uint32_t a : expects(e)) if (!j.got.count(a | uint32_t(p) << 14)) { if (++miss <= 6) l += " " + hex(a | uint32_t(p) << 14) + ","; } line("  part " + std::to_string(p + 1) + ": " + engineName(e) + (miss ? ", not sent:" + l + " " + std::to_string(miss) + " in all" : ", complete")); }
            chk.first = j.got; if (j.got.empty()) { line("Messages from the synth so far: " + std::to_string(chk.heard) + ". Trying smaller questions:"); chk.stage = 7; chk.since = clock; return; } chk.stage = 3; start(Job::Check, addr4(kHeader, 4, 0, 0), 5000); return;
        }
        if (chk.stage == 3)
        {
            line(j.got == chk.first ? "  both readings are the same" : "  THE TWO READINGS DIFFER"); std::set<int> seenBlock; Perf t(d); t.mem = j.got;
            for (auto& b : j.got) { const int bi = now_.blockAt(b.first); if (bi < 0) continue; const int part = Perf::partOf(b.first); if (part > 0 && !seenBlock.insert(bi << 4 | int(t.engine(part))).second) continue; Ref r; idxOf(bi, b.first, r.i); for (int id : d.blocks[size_t(bi)].params) { const auto& p = d.params[size_t(id)]; if (p.reserved() || size_t(p.off + p.size) > b.second.size()) continue; r.param = id; if (now_.addr(r) != b.first) continue; chk.list.push_back({ r, t.get(r) }); } }
            chk.stage = 4; return;
        }
        if (chk.stage == 5) { chk.stage = 6; start(Job::Check, addr4(kHeader, 0, 0, 0), 3000); return; } endCheck();
    }
    void endCheck() { const bool good = !chk.first.empty() && chk.wrong == 0 && chk.range == 0 && chk.silent == 0; line(good ? "\nResult: everything answered as expected." : "\nResult: there are differences, see above. Please send this file to Studio 87."); const Chk c = chk; chk = {}; report(c.text); say(c.first.empty() ? "The synth did not send its sound. The report says what was tried." : good ? "Check done: " + std::to_string(c.answered) + " values asked, all as expected" : "Check done: " + std::to_string(c.wrong + c.range + c.silent) + " differences, see the report", !good); }
    static Mem only(const Mem& m) { Mem o; for (auto& b : m) if (Perf::isPerf(b.first)) o.insert(b); return o; }
    void play(int id, const std::string& name)
    {
        if (id >= 100000) { if (size_t(id - 100000) >= list.size()) return; const Sound s = list[size_t(id - 100000)]; const auto* m = stored(s.bank, s.no); if (s.bank == 100) { if (m) { curBank = 100; curNo = s.no; load(*m); } return; } curBank = s.bank; curNo = s.no; select(66, s.bank - 1, s.no); if (m && !online) load(*m, false); return; }
        curBank = 0; curNo = id; select(65, id / 128, id % 128); if (!online) say(name + ": connect the synth to hear and edit it", true);
    }
    void select(int msb, int lsb, int pc) { int ch = 0; const Ref r = ref("sys", "MIDI I/O Channel"); if (now_.known(r)) ch = std::clamp(now_.get(r), 0, 15); out.push({ uint8_t(0xB0 | ch), 0, uint8_t(msb) }); out.push({ uint8_t(0xB0 | ch), 32, uint8_t(lsb) }); out.push({ uint8_t(0xC0 | ch), uint8_t(pc) }, 0, 5); quietUntil = clock + 900; readAt = clock + 450; compareOn = false; }
    void where(int msb, int lsb, int pc) { if (msb == 65 || msb == 63) { curBank = 0; curNo = lsb * 128 + pc; } else if ((msb == 66 || msb == 64) && lsb < 5) { curBank = lsb + 1; curNo = pc; } }
    void step(int by) { if (curBank == 100) { std::vector<int> n; for (size_t i = 0; i < list.size(); ++i) if (list[i].bank == 100) n.push_back(int(i)); for (size_t i = 0; i < n.size(); ++i) if (list[size_t(n[i])].no == curNo) { play(100000 + n[(i + n.size() + size_t(by + int(n.size()))) % n.size()], {}); return; } return; } if (curBank >= 1 && curBank < 6) { curNo = (curNo + by + 128) % 128; select(66, curBank - 1, curNo); return; } if (curBank < 0) { curBank = 0; curNo = by > 0 ? -1 : 0; for (size_t i = 0; i < d.perfs.size(); ++i) if (d.perfs[i].name == info("name")) { curNo = int(i); break; } } const int n = int(d.perfs.size()); curNo = (curNo + by + n) % n; play(curNo, d.perfs[size_t(curNo)].name); }
    void toPart(int id, int part, int from)
    {
        const int f = std::max(0, from - 1); if (id >= 100000) { if (size_t(id - 100000) >= list.size()) return; const Sound s = list[size_t(id - 100000)]; if (const auto* m = stored(s.bank, s.no)) { Perf t(d); t.mem = *m; if (t.engine(f) == Engine::None) { say("That sound has no part " + std::to_string(f + 1), true); return; } edit([&] { now_.copyPart(t, f, part); }, part, true); say(s.name + " is on part " + std::to_string(part + 1)); return; } }
        if (!online) { say("The synth is not connected", true); return; } start(Job::Part, addr4(kHeader, 0, id / 128, id % 128), 3000); job.part = part; job.from = f; say("Fetching the sound...");
    }
public:
    // ---- which synthesis a sound uses. Yamaha prints no list of it, so each preset is read from the synth once and remembered ----
    int kindOf(const Mem& m) const { Perf t(d); t.mem = m; int bits = 0, n = 0; for (int p = 0; p < 16; ++p) if (const Engine e = t.engine(p); e != Engine::None) { bits |= 1 << (int(e) - 1); ++n; } return n ? bits | n << 4 : -1; }   // bits 0 to 3: AWM2, drums, FM-X, AN-X, then the number of parts
    void learnKind(int no, const Mem& m) { const int k = kindOf(m); if (k < 0) { scanSkip.insert(no); return; } int& x = kinds[size_t(no)]; kindsKnown += x < 0; x = k; }
    void saveKinds() { platform("kinds", 0, 0, {}); }
    std::string kindText() const { std::string s = "MODX M preset types 1\n"; for (size_t i = 0; i < kinds.size(); ++i) if (kinds[i] >= 0) s += std::to_string(i + 1) + "\t" + std::to_string(kinds[i]) + "\n"; return s; }
    void kindText(const std::string& s) { const auto l = split(s, '\n'); if (l.empty() || l[0].compare(0, 21, "MODX M preset types 1") != 0) return; for (size_t i = 1; i < l.size(); ++i) { const int no = std::atoi(l[i].c_str()) - 1; const auto t = l[i].find('\t'); if (t == std::string::npos || no < 0 || size_t(no) >= kinds.size()) continue; const int k = std::atoi(l[i].c_str() + t); if ((k & 15) == 0 || k >> 4 < 1 || k >> 4 > 16) continue; kindsKnown += kinds[size_t(no)] < 0; kinds[size_t(no)] = k; } }
    void scan() { if (scanning) { scanning = false; if (job.kind == Job::Kinds) job = {}; saveKinds(); say("Stopped. What was read is kept."); return; } if (!online) { scanNote = "The synth is not connected, so the types could not be read."; say(scanNote, true); return; } scanNote.clear(); scanning = true; scanMiss = scanDone = 0; scanSkip.clear(); scanFrom = clock; kindWait = 5000; say("Reading what kind of sound each preset is. You can go on playing."); }
    void nextKind()
    {
        for (size_t i = 0; i < kinds.size(); ++i) if (kinds[i] < 0 && !scanSkip.count(int(i))) { start(Job::Kinds, addr4(kHeader, 0, int(i) / 128, int(i) % 128), kindWait); job.no = int(i); return; }
        scanning = false; saveKinds(); say(kindsKnown == int(kinds.size()) ? "Done: the type of every preset is known" : "Done: " + std::to_string(kindsKnown) + " of " + std::to_string(kinds.size()) + " presets are known");
    }
    float scanLeft() const { if (!scanning || scanDone < 8) return -1; return float((clock - scanFrom) / scanDone * double(int(kinds.size()) - kindsKnown - int(scanSkip.size())) / 1000); }
    std::string scanNote; bool scanning = false; int scanMiss = 0, scanDone = 0, kindsKnown = 0; double scanFrom = 0; std::set<int> scanSkip; std::vector<int> kinds;
    int kindAt(int no) override { return no >= 0 && size_t(no) < kinds.size() ? kinds[size_t(no)] : -1; }
private:
    void favour(const std::string& n) { if (n.empty()) return; if (!favs.erase(n)) favs.insert(n); platform("favs", 0, 0, {}); }
    void relist() { list.clear(); for (auto& e : lib) { Perf t(d); t.mem = e.second; Sound s; s.name = t.str("name", {}); if (s.name.empty()) { s.name = t.str("pname", {}); if (s.name.empty()) s.name = "Sound " + std::to_string((e.first & 255) + 1); } s.bank = e.first >> 8; s.no = e.first & 255; const Ref a = ref("com2", "Performance Main Category"), b = ref("com2", "Performance Sub Category"); s.main = t.get(a); s.sub = t.get(b); s.engines = kindOf(e.second); list.push_back(s); } }
    Bytes rehead(const Mem& m, int b, int c, int e) const { return flat(dumpOf(m, b, c, e)); }
    static void append(Bytes& o, const Bytes& b) { o.insert(o.end(), b.begin(), b.end()); }
    void sendLive(int b, int p) { out.push(bulk(device, addr4(kHeader, 7, 0x10 | b, p), {})); for (auto& m : now_.mem) { const int h = int(m.first >> 14), mid = int(m.first >> 7 & 127); if (h == 3 && mid >= 0x10 && (mid & 15) == p) out.push(bulk(device, m.first << 7, m.second), 0, cpuGap); } out.push(bulk(device, addr4(kFooter, 7, 0x10 | b, p), {})); say("Page sent"); }
    void liveAdd(int p, int s) { if (curBank < 0 || curBank == 100) { say("Pick a preset or a user sound first, then add it", true); return; } const auto put = [&](const char* n, int v) { set(ref("lsslot", n, p, 0, 0, s), v); }; put("Bank Select MSB", curBank ? 66 : 65); put("Bank Select LSB", curBank ? curBank - 1 : curNo / 128); put("Performance Number", curNo % 128); put("Performance Volume", 100); put("Slot Switch", 1); put("Slot Type", 0); text("lsname", { uint8_t(p), 0, 0, uint8_t(s) }, 20, info("name")); say("Added. Click \"Send this page\" to put it in the synth."); }
    void livePlay(int p, int s) { const auto g = [&](const char* n) { return now_.get(ref("lsslot", n, p, 0, 0, s)); }; where(g("Bank Select MSB"), g("Bank Select LSB"), g("Performance Number")); select(g("Bank Select MSB"), g("Bank Select LSB"), g("Performance Number")); }

    const Data& d; Perf now_, orig; std::vector<Sound> list; std::map<int, Mem> lib; std::map<int, Mem> fileBank; std::deque<Step> done, undone; std::vector<std::pair<Ref, std::pair<int, int>>> group; std::unordered_map<uint64_t, double> stamp; std::shared_ptr<Mem> morphBefore;
    std::vector<std::pair<Ref, int>> held; std::vector<std::pair<Ref, std::pair<int, int>>> both; Ref fxRef; std::string message; double messageAt = -1e9, readAt = 0, fxAt = 0, verifyAt = 0, askedUntil = 0, heard = 0, askedAt = 0, pollLeft = 0, quietUntil = 0; double tempo = 0; std::vector<int> places; size_t bankAt = 0; int bankGot = 0, bankBad = 0, bankMiss = 0, writing = 0, writeBank = 0; double bankWait = 2500, writeAt = 0; std::map<int, Mem> written; Mem toStore, shown; bool noCopy = false, storedTwice = false; std::set<uint32_t> expected[6]; bool messageBad = false, tempoSync = false, morphing = false, changedByPanel = false; float edited = 0, morphX = 0.5f, morphY = 0.5f; unsigned solo = 0, opMute = 0, opSolo = 0; int opPart = 0, grouping = 0, asked = 0, pollN = 0, nameAt = 0, inMsb = 65, inLsb = 0, vBank = 0, vNo = 0, backup = -1, liveBank = 0, sentTempo = 0; size_t visAt = 0, sending = 0;
};
// A pretend MODX M for the tests and the mockup: keeps a memory like the real one and answers requests the way the Data List describes
class FakeSynth
{
public:
    explicit FakeSynth(const Data& data) : buf(data), d(data) {}
    Perf buf; Bytes lastBad; std::map<int, Perf::Mem_t> user; int device = 0; bool receiveBulk = true; std::function<bool(int msb, int lsb, int pc, Perf&)> preset; std::deque<Bytes> answers; int bad = 0, counts = Count::usual;   // counts: what its byte count adds to the data; anything else is refused
    void midi(const Bytes& m) { const int was = bad; const size_t had = answers.size(); take(m); for (size_t i = had; i < answers.size(); ++i) { auto& a = answers[i]; if (a.size() > 13 && a[0] == 0xF0 && a[1] == 0x43 && a[2] < 16) { const size_t n = a.size() - 14 + size_t(counts); a[5] = uint8_t(n >> 7 & 127); a[6] = uint8_t(n & 127); } } if (bad != was) lastBad = m; }
    void take(const Bytes& m)
    {
        if (m.empty()) return; if (m[0] < 0xF0) { if ((m[0] & 0xF0) == 0xB0 && m.size() > 2) { if (m[1] == 0) msb = m[2]; if (m[1] == 32) lsb = m[2]; } else if ((m[0] & 0xF0) == 0xC0) { if (msb == 66) { const auto it = user.find(lsb << 7 | m[1]); if (it != user.end()) buf.mem = it->second; } else if (preset) preset(msb, lsb, m[1], buf); } return; }
        if (m.size() == 11 && m[1] == 0x43 && (m[2] & 15) == device && m[3] == 0x7F && m[4] == 0x1C && m[5] == kModel)
        {
            const uint32_t a3 = uint32_t(m[6]) << 14 | uint32_t(m[7]) << 7 | m[8]; const int off = m[9];
            if ((m[2] >> 4) == 3) { const int bi = buf.blockAt(a3); if (bi < 0) { ++bad; return; } for (int id : d.blocks[size_t(bi)].params) { const auto& p = d.params[size_t(id)]; if (p.off != off) continue; const auto it = buf.mem.find(a3); uint8_t v[2] = { uint8_t(p.size == 1 ? p.def & 127 : p.def >> 7 & 127), uint8_t(p.def & 127) }; if (it != buf.mem.end() && it->second.size() >= size_t(off + p.size)) for (int i = 0; i < p.size; ++i) v[i] = it->second[size_t(off + i)]; answers.push_back(change(device, a3, off, v, p.size)); return; } ++bad; return; }
            if ((m[2] >> 4) == 2 && m[6] == 4) { if (m[7] == 4 && m[8] == 0 && off == 0) give(buf.mem, 4, 0, 0); else if (m[7] == 1) { const auto it = user.find(m[8] << 7 | off); if (it != user.end()) give(it->second, 1, m[8], off); } else if (m[7] == 0 && preset) { Perf t(d); if (preset(65, m[8], off, t)) give(t.mem, 0, m[8], off); } else if (m[7] == 7) { answers.push_back(bulk(device, addr4(4, 7, m[8], off), {})); for (auto& b : buf.mem) if (int(b.first >> 14) == 3 && int(b.first >> 7 & 127) >= 16 && int(b.first >> 7 & 15) == off) answers.push_back(bulk(device, b.first << 7, b.second)); answers.push_back(bulk(device, addr4(5, 7, m[8], off), {})); } } return;
        }
        if (m.size() == 6 && m[1] == 0x7E && m[3] == 6) { answers.push_back({ 0xF0, 0x7E, 0x7F, 0x06, 0x02, 0x43, 0x00, 0x41, 0x6E, 0x06, 0, 0, 0, 0, 0xF7 }); return; }
        const Msg k = parse(m.data(), m.size()); if (!k.ok || k.dev != device) { ++bad; return; } if (k.kind == Msg::Change) { if (!buf.write(k.addr, k.data, k.n)) ++bad; return; } if (k.kind != Msg::Bulk || !receiveBulk) return; if (k.extra != counts) { ++bad; return; }
        const int h = int(k.addr >> 21); if (h == kHeader) { in.clear(); head = k.addr; open = true; } else if (h == kFooter) { if ((k.addr & 0x1FFFFF) != (head & 0x1FFFFF) || !open) { ++bad; return; } open = false; const int a = int(head >> 14 & 127), b = int(head >> 7 & 127), c = int(head & 127); if (a == 1) user[b << 7 | c] = in; else if (a == 4 && b == 0) { Perf::Mem_t keep; for (auto& q : buf.mem) if (!Perf::isPerf(q.first)) keep.insert(q); for (auto& q : in) keep[q.first] = q.second; buf.mem = keep; } else if (a == 4 && b == 1) { Perf t(d); t.mem = in; buf.copyPart(t, c, c); } else for (auto& q : in) buf.mem[q.first] = q.second; } else if (open) { if (buf.blockAt(uint32_t(k.addr >> 7)) < 0) ++bad; Perf::add(in, k.addr, k.data, k.n); } else ++bad;
    }
private:
    void give(const Perf::Mem_t& m, int a, int b, int c) { Perf t(d); t.mem = m; for (auto& x : t.dump(device, a, b, c)) answers.push_back(x); }
    const Data& d; Perf::Mem_t in; uint32_t head = 0; bool open = false; int msb = 65, lsb = 0;
};
}
