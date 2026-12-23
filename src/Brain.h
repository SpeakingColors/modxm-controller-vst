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
    explicit Brain(const Data& data) : d(data), now_(data), orig(data) {}
    Outbox out; bool compareOn = false, follow = true, autoread = true, notes = true, mpe = false; int device = 0, mpeBase = 0, mpeCount = 0;
    double clock = 0; std::vector<Ref> visible; bool online = false; float cpuGap = 2;

    // ---- what the platform adds ----
    virtual void moved(const Ref&, int) {} virtual void gesture(const Ref&, bool) {}
    virtual void platform(const std::string&, int, int, const std::string&) {} virtual std::string platInfo(const std::string&, int) { return {}; } virtual float platNum(const std::string&, int) { return 0; }
    virtual void saveBytes(const std::string& /*name*/, const Bytes&) {} virtual void keep(int /*bank*/, int /*no*/, const std::string& /*name*/, const Bytes&) {}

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
        if (k == "name") return now_.str("name", {}); if (k == "message") return clock - messageAt < (messageBad ? 9000 : 4500) || job.kind ? message : std::string();
        if (k == "status") return job.kind == Job::Bank ? "Reading bank" : job.kind ? "Reading..." : online ? out.size() > 60 ? "Sending..." : "Connected" : platInfo("status", a); if (k == "device") return std::to_string(device + 1); if (k == "tempo") return std::to_string(int(std::lround(tempo)));
        return platInfo(k, a);
    }
    float num(const std::string& k, int a = 0) override
    {
        if (k == "undo") return float(done.size()); if (k == "redo") return float(undone.size()); if (k == "edited") return edited; if (k == "message") return messageBad; if (k == "compare") return compareOn; if (k == "online") return online ? 1.f : platNum("online", a); if (k == "solo") return float(solo >> a & 1); if (k == "opmute") return float(opMute >> a & 1); if (k == "opsolo") return float(opSolo >> a & 1);
        if (k == "asked") return clock < askedUntil; if (k == "filebank") return float(fileBank.size()); if (k == "busy") return job.kind != 0 || out.size() > 60; if (k == "progress") return job.kind == Job::Bank ? float(job.no) / 128 : sending && out.size() ? 1 - float(out.size()) / float(sending) : 0; if (k == "temposync") return tempoSync; if (k == "fav") return favs.count(info("name")) > 0; if (k == "favs") return float(favs.size()); if (k.compare(0, 6, "isfav:") == 0) return favs.count(k.substr(6)) > 0;
        if (k == "follow") return follow; if (k == "autoread") return autoread; if (k == "notes") return notes; if (k == "mpe") return mpe; return platNum(k, a);
    }
    void cmd(const std::string& c, int a = 0, int b = 0, const std::string& s = {}) override
    {
        if (c == "group") { if (a) { ++grouping; if (grouping == 1) group.clear(); } else if (grouping > 0 && --grouping == 0 && !group.empty()) push({ group, nullptr, nullptr }); }
        else if (c == "undo") back(done, undone, true); else if (c == "redo") back(undone, done, false);
        else if (c == "solo") { solo ^= 1u << a; overlay(); } else if (c == "opmute" || c == "opsolo") { unsigned& m = c == "opmute" ? opMute : opSolo; if (b != opPart) { const int was = opPart; opPart = b; const unsigned om = opMute, os = opSolo; opMute = opSolo = 0; if (om || os) opOverlay(was); } m ^= 1u << a; opOverlay(b); }
        else if (c == "part") { opOverlayOff(); }
        else if (c == "read") read(); else if (c == "send") { sendAll(); say("Sent to the synth"); } else if (c == "stop") { job = {}; backup = -1; out.clear(); say("Stopped"); }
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
        else if (c == "sound") play(a, s); else if (c == "loadpart") toPart(a, b & 15, b >> 4); else if (c == "step") step(a);
        else if (c == "fav") { favour(info("name")); } else if (c == "favname") favour(s);
        else if (c == "readbank") { backup = -1; startBank(a); } else if (c == "backup") { backup = 0; startBank(0); }
        else if (c == "store") store(a, b); else if (c == "save") saveBytes(info("name"), flat(now_.dump(device, 4, 0, 0))); else if (c == "savepart") saveBytes(now_.str("pname", { uint8_t(a) }) + " (part)", flat(now_.partDump(device, a, 0)));
        else if (c == "savebank") { Bytes o; int n = 0; for (auto& e : lib) if (e.first >> 8 == a + 1) { append(o, rehead(e.second, 1, a, e.first & 127)); ++n; } if (n) saveBytes("User bank " + std::to_string(a + 1), o); else say("Read this bank from the synth first", true); }
        else if (c == "writebank") { if (!online) say("The synth is not connected", true); else { const int n = sendBankFile(a); say("Writing " + std::to_string(n) + " sounds to User " + std::to_string(a + 1)); } }
        else if (c == "readsystem") { for (const char* k : { "sys", "seq", "tmp", "rem" }) ask(k, {}); for (int i = 0; i < 8; ++i) ask("mtune", { 0, uint8_t(i) }); if (!online) say("The synth is not connected", true); }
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
        const Msg k = parse(m, n); if (k.kind == Msg::Other || !k.ok) return; online = true; heard = clock; asked = 0; if (k.kind == Msg::Identity) return;
        const int hi = int(k.addr >> 21), lo3 = int(k.addr >> 7);
        if (k.kind == Msg::Bulk && hi == kHeader) { job.got.clear(); job.open = true; job.head = k.addr; job.deadline = clock + 2500; return; }
        if (k.kind == Msg::Bulk && hi == kFooter) { finish(); return; }
        if (k.kind == Msg::Bulk) { if (job.open) { job.got[uint32_t(lo3)] = Bytes(k.data, k.data + k.n); job.deadline = clock + 2500; } else now_.write(k.addr, k.data, k.n); return; }
        // one value: ignore the echo of something that is being moved here right now
        Ref r = locate(k.addr); if (!r.ok()) return; const auto it = stamp.find(key(r)); if (it != stamp.end() && clock - it->second < 900) return; const auto& p = now_.par(r.param); if (int(k.n) < p.size) return; const int v = p.size == 1 ? k.data[0] : k.data[0] << 7 | k.data[1];
        const bool was = now_.known(r); if (was && now_.get(r) == v) return; if (compareOn) return; if (p.block == d.blockByKey.at("p1") && solo && p.name == "Mute Switch") return; if ((opMute || opSolo) && p.name == "Operator Level") return;
        now_.write(k.addr, k.data, k.n); changedByPanel = true; moved(r, v); if (p.block == d.blockByKey.at("name") && was && autoread && clock > quietUntil && !job.kind) readAt = clock + 500;
    }
    void tick(double ms)
    {
        clock += ms; if (online && asked > 6 && clock - heard > 2500) { online = false; asked = 0; }
        if (job.kind && clock > job.deadline) { if (job.kind == Job::Bank) { nextInBank(); } else { const bool any = !job.got.empty(); if (any) finish(); else if (job.kind == Job::Verify) { job = {}; lib.erase((vBank + 1) << 8 | vNo); relist(); say("The synth did not keep the sound. Turn MIDI Receive Bulk on (Utility, Settings, Advanced).", true); } else { job = {}; say(online ? "The synth did not send the sound. Check MIDI Receive Bulk and the device number." : "The synth is not connected", true); } } }
        if (readAt > 0 && clock > readAt) { readAt = 0; read(); } if (fxAt > 0 && clock > fxAt) { fxAt = 0; const auto& b = d.blocks[size_t(now_.par(fxRef.param).block)]; ask(b.key.c_str(), fxRef.i, 4); }
        if (verifyAt > 0 && clock > verifyAt && out.size() == 0) { verifyAt = 0; start(Job::Verify, addr4(kHeader, 1, vBank, vNo), 3000); }
        if (tempoSync && std::lround(tempo) != sentTempo && tempo > 0) { sentTempo = int(std::lround(tempo)); const Ref r = ref("com2", "Tempo"); set(r, sentTempo); }
        if (out.size() == 0) sending = 0; pollLeft -= ms; if (!job.kind && out.size() < 3 && pollLeft <= 0) poll();
    }
    void setTempo(double t) { tempo = t; }
    // Sounds from files: every performance found in it. Returns how many.
    int addFile(const std::string& name, const Bytes& raw, int bank = 100, int no = -1, bool open = false, bool refresh = true)
    {
        std::vector<Mem> all; Mem cur; std::vector<uint32_t> heads; uint32_t head = 0; bool in = false; const bool smf = raw.size() > 4 && raw[0] == 'M' && raw[1] == 'T' && raw[2] == 'h';
        for (size_t i = 0; i < raw.size(); ++i) { if (raw[i] != 0xF0) continue; Bytes m { 0xF0 }; size_t j = i + 1; if (smf) { while (j < raw.size() && raw[j] >= 128) ++j; ++j; } while (j < raw.size() && raw[j] < 128 && m.size() < 20000) m.push_back(raw[j++]); if (j >= raw.size() || raw[j] != 0xF7) continue; m.push_back(0xF7); i = j; const Msg k = parse(m.data(), m.size()); if (k.kind != Msg::Bulk || !k.ok) continue; const int h = int(k.addr >> 21);
            if (h == kHeader) { cur.clear(); head = k.addr; in = true; } else if (h == kFooter) { if (!cur.empty()) { all.push_back(cur); heads.push_back(head); } cur.clear(); in = false; } else cur[k.addr >> 7] = Bytes(k.data, k.data + k.n); }
        (void) in; if (all.empty() && !cur.empty()) { all.push_back(cur); heads.push_back(0); }
        if (all.empty()) return 0; if (open && all.size() == 1) { Perf t(d); t.mem = all[0]; int parts = 0; for (int p = 0; p < 16; ++p) parts += t.engine(p) != Engine::None; const bool whole = t.mem.count(d.blocks[size_t(d.blockByKey.at("com1"))].addr({})) > 0; if (whole) { load(all[0]); say("Loaded " + name); } else if (parts) { int to = 0; while (to < 15 && now_.engine(to) != Engine::None) ++to; int from = 0; while (t.engine(from) == Engine::None) ++from; edit([&] { now_.copyPart(t, from, to); }, to, true); say("Loaded " + name + " into part " + std::to_string(to + 1)); } return 1; }
        for (size_t i = 0; i < all.size(); ++i) { int b = bank, n = no; const int h1 = int(heads[i] >> 14 & 127), h2 = int(heads[i] >> 7 & 127), h3 = int(heads[i] & 127); if (bank == 100 && h1 == 1 && h2 < 5 && all.size() > 1) { fileBank[int(h3)] = all[i]; continue; } if (n < 0) { n = 0; while (lib.count(b << 8 | n)) ++n; } lib[b << 8 | n] = all[i]; }
        if (!fileBank.empty() && open) say("Bank file read: " + std::to_string(fileBank.size()) + " sounds. Pick the bank to write in Transfer."); if (refresh) relist(); return int(all.size());
    }
    int sendBankFile(int bank) { int n = 0; for (auto& e : fileBank) { for (auto& m : dumpOf(e.second, 1, bank, e.first)) out.push(m, 0, cpuGap); lib[(bank + 1) << 8 | e.first] = e.second; ++n; } sending = out.size(); fileBank.clear(); relist(); return n; }
    void refreshList() { relist(); }
    void forget(int bank, int no) { lib.erase(bank << 8 | no); relist(); }
    std::set<std::string> favs; std::string favText() const { std::string s; for (auto& f : favs) s += f + "\n"; return s; }
    void favText(const std::string& s) { favs.clear(); for (auto& f : split(s, '\n')) if (!f.empty()) favs.insert(f); }
    Ref ref(const char* block, const char* name, int p = 0, int u = 0, int l = 0, int m = 0) const { Ref r; r.param = d.find(block, std::string(name)); r.i = { uint8_t(p), uint8_t(u), uint8_t(l), uint8_t(m) }; return r; }
    void read() { start(Job::Read, addr4(kHeader, 4, 0, 0), 2500); }
    void load(const Mem& m, bool send = true) { for (auto it = now_.mem.begin(); it != now_.mem.end();) if (Perf::isPerf(it->first)) it = now_.mem.erase(it); else ++it; for (auto& b : m) if (Perf::isPerf(b.first)) now_.mem[b.first] = b.second; orig.mem = now_.mem; done.clear(); undone.clear(); edited = 0; compareOn = false; solo = opMute = opSolo = 0; quietUntil = clock + 1500; if (send) sendAll(); notifyAll(); }
    virtual void notifyAll() {}
    void sendAll() { for (auto& m : now_.dump(device, 4, 0, 0)) out.push(m, 0, cpuGap); sending = out.size(); quietUntil = clock + 2500; }
    Bytes state() const { return flat(now_.dump(device, 4, 0, 0)); }
    const Mem* stored(int bank, int no) const { const auto it = lib.find(bank << 8 | no); return it == lib.end() ? nullptr : &it->second; }
    static Bytes flat(const std::vector<Bytes>& v) { Bytes o; for (auto& m : v) o.insert(o.end(), m.begin(), m.end()); return o; }
    std::vector<Bytes> dumpOf(const Mem& m, int b, int c, int e) const { Perf t(d); t.mem = m; return t.dump(device, b, c, e); }
    int curBank = -1, curNo = 0;   // where the sound came from: 0 presets (curNo counts through), 1 to 5 user banks
    Ref locate(uint32_t a4) const { Ref r; const int bi = now_.blockAt(a4 >> 7); if (bi < 0) return r; const int off = int(a4 & 127); for (int id : d.blocks[size_t(bi)].params) if (now_.par(id).off == off) { r.param = id; break; } if (!r.ok()) return r; idxOf(bi, a4 >> 7, r.i); return r; }
private:
    struct Step { std::vector<std::pair<Ref, std::pair<int, int>>> v; std::shared_ptr<Mem> a, b; };
    struct Job { enum { None, Read, Bank, Verify, Part }; int kind = 0, bank = 0, no = 0, part = 0, from = 0; bool open = false; uint32_t head = 0; double deadline = 0; Mem got; } job;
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
    void text(const char* k, Idx i, int n, std::string s) { s.resize(size_t(n), ' '); for (int j = 0; j < n; ++j) { Ref r; r.param = d.find(k, j); if (!r.ok()) return; r.i = i; int ch = (unsigned char) s[size_t(j)]; if (ch < 32 || ch > 126) ch = 32; if (now_.get(r) != ch || !now_.known(r)) { now_.set(r, ch); if (grouping || std::string(k).compare(0, 2, "ls") == 0) sendParam(r); } } }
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
    void start(int kind, uint32_t a4, double wait) { job = {}; job.kind = kind; job.deadline = clock + wait; ask4(a4); }
    void poll()
    {
        pollLeft = 25; if (!online) { pollLeft = 700; const Ref r = ref("com2", "Performance Volume"); out.push(request(device, now_.addr(r), now_.par(r.param).off, false), 0, 2); ++asked; askedAt = clock; return; } if (!follow) { if (++pollN % 40) return; }
        if (++pollN % 5 == 0) { nameAt = (nameAt + 1) % 20; Ref r; r.param = d.find("name", nameAt); out.push(request(device, now_.addr(r), nameAt, false), 0, 2); } else if (!visible.empty()) { visAt = (visAt + 1) % visible.size(); const Ref r = visible[visAt]; if (!r.ok() || !held.empty()) return; out.push(request(device, now_.addr(r), now_.par(r.param).off, false), 0, 2); } ++asked; askedAt = clock;
    }
    void finish()
    {
        const Job j = job; job = {}; if (j.got.empty()) { if (j.kind == Job::Bank) { job = j; nextInBank(); } return; } bool live = false; for (auto& b : j.got) if (!Perf::isPerf(b.first)) { now_.mem[b.first] = b.second; live = true; } if (live) return;
        const int h1 = int(j.head >> 14 & 127), h2 = int(j.head >> 7 & 127), h3 = int(j.head & 127);
        if (j.kind == Job::Bank) { lib[(j.bank + 1) << 8 | j.no] = j.got; Perf t(d); t.mem = j.got; keep(j.bank + 1, j.no, t.str("name", {}), flat(dumpOf(j.got, 1, j.bank, j.no))); job = j; job.got.clear(); nextInBank(); return; }
        if (j.kind == Job::Verify) { const auto* s = stored(vBank + 1, vNo); int bad = 0; if (s) for (auto& b : *s) { const auto it = j.got.find(b.first); if (it != j.got.end() && it->second != b.second) ++bad; } if (s && !bad) { say("Stored in User " + std::to_string(vBank + 1) + ", place " + std::to_string(vNo + 1) + ", and checked"); orig.mem = now_.mem; edited = 0; curBank = vBank + 1; curNo = vNo; keep(vBank + 1, vNo, info("name"), flat(dumpOf(*s, 1, vBank, vNo))); } else say("The synth did not keep the sound. Turn MIDI Receive Bulk on (Utility, Settings, Advanced).", true); return; }
        if (j.kind == Job::Part) { Perf t(d); t.mem = j.got; if (t.engine(j.from) == Engine::None) { say("That sound has no part " + std::to_string(j.from + 1), true); return; } edit([&] { now_.copyPart(t, j.from, j.part); }, j.part, true); say("Loaded into part " + std::to_string(j.part + 1)); return; }
        if (j.kind == Job::Read || (h1 == 4 && h2 == 0 && h3 == 0)) { load(j.got, false); if (j.kind) say("Read " + info("name")); return; }
        if (h1 == 4 && h2 == 1) { Perf t(d); t.mem = j.got; now_.copyPart(t, h3, h3); notifyAll(); }
    }
    void startBank(int b) { if (!online) { say("The synth is not connected", true); return; } job = {}; job.kind = Job::Bank; job.bank = b; job.no = -1; nextInBank(); }
    void nextInBank() { const int b = job.bank, n = job.no + 1; if (n > 127) { job = {}; relist(); int c = 0; for (auto& e : lib) c += e.first >> 8 == b + 1; say("User " + std::to_string(b + 1) + ": " + std::to_string(c) + " sounds read"); if (backup >= 0 && ++backup < 5) startBank(backup); else backup = -1; return; } job = {}; job.kind = Job::Bank; job.bank = b; job.no = n; job.deadline = clock + 700; say("User " + std::to_string(b + 1) + ", sound " + std::to_string(n + 1) + " of 128"); ask4(addr4(kHeader, 1, b, n)); if (n % 16 == 0) relist(); }
    void store(int b, int n)
    {
        if (!online) { say("The synth is not connected", true); return; } const auto* there = stored(b + 1, n); if (clock >= askedUntil) { askedUntil = clock + 6000; Perf t(d); if (there) t.mem = *there; say(there ? "This replaces \"" + t.str("name", {}) + "\". Click once more to do it." : "This replaces what is stored there. Click once more to do it."); return; } askedUntil = 0;
        lib[(b + 1) << 8 | n] = only(now_.mem); for (auto& m : now_.dump(device, 1, b, n)) out.push(m, 0, cpuGap); sending = out.size(); vBank = b; vNo = n; verifyAt = clock + 500; say("Storing..."); relist();
    }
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
    void favour(const std::string& n) { if (n.empty()) return; if (!favs.erase(n)) favs.insert(n); platform("favs", 0, 0, {}); }
    void relist() { list.clear(); for (auto& e : lib) { Perf t(d); t.mem = e.second; Sound s; s.name = t.str("name", {}); if (s.name.empty()) { s.name = t.str("pname", {}); if (s.name.empty()) s.name = "Sound " + std::to_string((e.first & 255) + 1); } s.bank = e.first >> 8; s.no = e.first & 255; const Ref a = ref("com2", "Performance Main Category"), b = ref("com2", "Performance Sub Category"); s.main = t.get(a); s.sub = t.get(b); list.push_back(s); } }
    Bytes rehead(const Mem& m, int b, int c, int e) const { return flat(dumpOf(m, b, c, e)); }
    static void append(Bytes& o, const Bytes& b) { o.insert(o.end(), b.begin(), b.end()); }
    void sendLive(int b, int p) { out.push(bulk(device, addr4(kHeader, 7, 0x10 | b, p), {})); for (auto& m : now_.mem) { const int h = int(m.first >> 14), mid = int(m.first >> 7 & 127); if (h == 3 && mid >= 0x10 && (mid & 15) == p) out.push(bulk(device, m.first << 7, m.second), 0, cpuGap); } out.push(bulk(device, addr4(kFooter, 7, 0x10 | b, p), {})); say("Page sent"); }
    void liveAdd(int p, int s) { if (curBank < 0 || curBank == 100) { say("Pick a preset or a user sound first, then add it", true); return; } const auto put = [&](const char* n, int v) { set(ref("lsslot", n, p, 0, 0, s), v); }; put("Bank Select MSB", curBank ? 66 : 65); put("Bank Select LSB", curBank ? curBank - 1 : curNo / 128); put("Performance Number", curNo % 128); put("Performance Volume", 100); put("Slot Switch", 1); put("Slot Type", 0); text("lsname", { uint8_t(p), 0, 0, uint8_t(s) }, 20, info("name")); say("Added. Click \"Send this page\" to put it in the synth."); }
    void livePlay(int p, int s) { const auto g = [&](const char* n) { return now_.get(ref("lsslot", n, p, 0, 0, s)); }; where(g("Bank Select MSB"), g("Bank Select LSB"), g("Performance Number")); select(g("Bank Select MSB"), g("Bank Select LSB"), g("Performance Number")); }

    const Data& d; Perf now_, orig; std::vector<Sound> list; std::map<int, Mem> lib; std::map<int, Mem> fileBank; std::deque<Step> done, undone; std::vector<std::pair<Ref, std::pair<int, int>>> group; std::unordered_map<uint64_t, double> stamp; std::shared_ptr<Mem> morphBefore;
    std::vector<std::pair<Ref, int>> held; std::vector<std::pair<Ref, std::pair<int, int>>> both; Ref fxRef; std::string message; double messageAt = -1e9, readAt = 0, fxAt = 0, verifyAt = 0, askedUntil = 0, heard = 0, askedAt = 0, pollLeft = 0, quietUntil = 0; double tempo = 0; bool messageBad = false, tempoSync = false, morphing = false, changedByPanel = false; float edited = 0, morphX = 0.5f, morphY = 0.5f; unsigned solo = 0, opMute = 0, opSolo = 0; int opPart = 0, grouping = 0, asked = 0, pollN = 0, nameAt = 0, inMsb = 65, inLsb = 0, vBank = 0, vNo = 0, backup = -1, liveBank = 0, sentTempo = 0; size_t visAt = 0, sending = 0;
};
// A pretend MODX M for the tests and the mockup: keeps a memory like the real one and answers requests the way the Data List describes
class FakeSynth
{
public:
    explicit FakeSynth(const Data& data) : buf(data), d(data) {}
    Perf buf; Bytes lastBad; std::map<int, Perf::Mem_t> user; int device = 0; bool receiveBulk = true; std::function<bool(int msb, int lsb, int pc, Perf&)> preset; std::deque<Bytes> answers; int bad = 0;
    void midi(const Bytes& m) { const int was = bad; take(m); if (bad != was) lastBad = m; }
    void take(const Bytes& m)
    {
        if (m.empty()) return; if (m[0] < 0xF0) { if ((m[0] & 0xF0) == 0xB0 && m.size() > 2) { if (m[1] == 0) msb = m[2]; if (m[1] == 32) lsb = m[2]; } else if ((m[0] & 0xF0) == 0xC0) { if (msb == 66) { const auto it = user.find(lsb << 7 | m[1]); if (it != user.end()) buf.mem = it->second; } else if (preset) preset(msb, lsb, m[1], buf); } return; }
        if (m.size() == 11 && m[1] == 0x43 && (m[2] & 15) == device && m[3] == 0x7F && m[4] == 0x1C && m[5] == kModel)
        {
            const uint32_t a3 = uint32_t(m[6]) << 14 | uint32_t(m[7]) << 7 | m[8]; const int off = m[9];
            if ((m[2] >> 4) == 3) { const int bi = buf.blockAt(a3); if (bi < 0) { ++bad; return; } for (int id : d.blocks[size_t(bi)].params) { const auto& p = d.params[size_t(id)]; if (p.off != off) continue; const auto it = buf.mem.find(a3); uint8_t v[2] = { uint8_t(p.size == 1 ? p.def & 127 : p.def >> 7 & 127), uint8_t(p.def & 127) }; if (it != buf.mem.end() && it->second.size() >= size_t(off + p.size)) for (int i = 0; i < p.size; ++i) v[i] = it->second[size_t(off + i)]; answers.push_back(change(device, a3, off, v, p.size)); return; } ++bad; return; }
            if ((m[2] >> 4) == 2 && m[6] == 4) { if (m[7] == 4 && m[8] == 0 && off == 0) give(buf.mem, 4, 0, 0); else if (m[7] == 1) { const auto it = user.find(m[8] << 7 | off); if (it != user.end()) give(it->second, 1, m[8], off); } else if (m[7] == 0 && preset) { Perf t(d); if (preset(65, m[8], off, t)) give(t.mem, 0, m[8], off); } else if (m[7] == 7) { answers.push_back(bulk(device, addr4(4, 7, m[8], off), {})); for (auto& b : buf.mem) if (int(b.first >> 14) == 3 && int(b.first >> 7 & 127) >= 16 && int(b.first >> 7 & 15) == off) answers.push_back(bulk(device, b.first << 7, b.second)); answers.push_back(bulk(device, addr4(5, 7, m[8], off), {})); } } return;
        }
        const Msg k = parse(m.data(), m.size()); if (!k.ok || k.dev != device) { ++bad; return; } if (k.kind == Msg::Change) { if (!buf.write(k.addr, k.data, k.n)) ++bad; return; } if (k.kind != Msg::Bulk || !receiveBulk) return;
        const int h = int(k.addr >> 21); if (h == kHeader) { in.clear(); head = k.addr; open = true; } else if (h == kFooter) { if ((k.addr & 0x1FFFFF) != (head & 0x1FFFFF) || !open) { ++bad; return; } open = false; const int a = int(head >> 14 & 127), b = int(head >> 7 & 127), c = int(head & 127); if (a == 1) user[b << 7 | c] = in; else if (a == 4 && b == 0) { Perf::Mem_t keep; for (auto& q : buf.mem) if (!Perf::isPerf(q.first)) keep.insert(q); for (auto& q : in) keep[q.first] = q.second; buf.mem = keep; } else if (a == 4 && b == 1) { Perf t(d); t.mem = in; buf.copyPart(t, c, c); } else for (auto& q : in) buf.mem[q.first] = q.second; } else if (open) { if (buf.blockAt(uint32_t(k.addr >> 7)) < 0) ++bad; in[k.addr >> 7] = Bytes(k.data, k.data + k.n); } else ++bad;
    }
private:
    void give(const Perf::Mem_t& m, int a, int b, int c) { Perf t(d); t.mem = m; for (auto& x : t.dump(device, a, b, c)) answers.push_back(x); }
    const Data& d; Perf::Mem_t in; uint32_t head = 0; bool open = false; int msb = 65, lsb = 0;
};
}
