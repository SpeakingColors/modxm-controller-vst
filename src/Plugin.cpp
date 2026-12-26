// MODX M Controller (Studio 87). The plugin around src/Brain.h (the sound, undo, messages, banks) and src/ui (the window).
// It opens the synth's USB MIDI ports and USB sound itself, because most DAWs do not let a plugin send SysEx.
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <BinaryData.h>
#include "SynthLink.h"
#if JUCE_LINUX
#include "Studio87Data.h"
#endif
#include "Brain.h"

namespace
{
std::string res(const char* d, int n) { return std::string(d, size_t(n)); }
const mx::Data& theData()   // shared by every copy of the plugin in the project
{
    static const mx::Data* d = [] { auto* x = new mx::Data(); x->load(res(BinaryData::blocks_tsv, BinaryData::blocks_tsvSize), res(BinaryData::params_tsv, BinaryData::params_tsvSize), res(BinaryData::lists_tsv, BinaryData::lists_tsvSize), res(BinaryData::fx_tsv, BinaryData::fx_tsvSize), res(BinaryData::tables_tsv, BinaryData::tables_tsvSize), res(BinaryData::names_tsv, BinaryData::names_tsvSize)); mx::Perf(*x).blockAt(0); return x; }(); return *d;
}
juce::File dataFolder()
{
   #if JUCE_LINUX
    if (const auto p = s87::productDir("MODX M Controller"); !p.empty()) return juce::File(juce::String(juce::CharPointer_UTF8(p.u8string().c_str())));   // one folder for every DAW, also Flatpak ones
   #endif
    auto d = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    d = d.getChildFile("Application Support");
   #endif
    return d.getChildFile("Studio 87/MODX M Controller");
}
mx::Bytes toBytes(const juce::MemoryBlock& m) { const auto* p = static_cast<const uint8_t*>(m.getData()); return { p, p + m.getSize() }; }
juce::String legal(const juce::String& s) { const auto n = juce::File::createLegalFileName(s).trim(); return n.isEmpty() ? juce::String("Sound") : n; }
}

class Processor;
// One automation lane. The first ones always mean the same control; the 128 free ones point at whatever the user picked in the window.
class Lane : public juce::AudioProcessorParameterWithID
{
public:
    Lane(Processor& p, const juce::String& id, const juce::String& nm, mx::Ref r) : AudioProcessorParameterWithID(juce::ParameterID(id, 1), nm), owner(p) { point(r); }
    void point(const mx::Ref& r) { const juce::SpinLock::ScopedLockType l(lock); ref = r; if (r.ok()) { const auto& q = theData().params[size_t(r.param)]; lo = q.lo; hi = std::max(q.lo + 1, q.hi); def = q.clamp(q.def); isSwitch = q.isSwitch(); } else { lo = 0; hi = 1; def = 0; isSwitch = false; } const int q0 = def; raw = q0; last = q0; value = norm(q0); }
    mx::Ref target() const { const juce::SpinLock::ScopedLockType l(lock); return ref; }
    float norm(int v) const { return juce::jlimit(0.0f, 1.0f, float(v - lo) / float(hi - lo)); }
    int rawOf(float v) const { return lo + juce::roundToInt(juce::jlimit(0.0f, 1.0f, v) * float(hi - lo)); }
    float getValue() const override { return value.load(); }
    void setValue(float v) override;
    void show(int v) { v = juce::jlimit(lo.load(), hi.load(), v); raw = v; last = v; if (std::abs(value.load() - norm(v)) > 1.0e-6f) setValueNotifyingHost(norm(v)); }   // moved in the window or on the synth: tells the DAW, sends nothing
    float getDefaultValue() const override { return norm(def); }
    juce::String getName(int n) const override;
    juce::String getText(float v, int n) const override;
    float getValueForText(const juce::String& t) const override { return norm(t.retainCharacters("-0123456789").getIntValue()); }
    int getNumSteps() const override { return hi - lo + 1; }
    bool isDiscrete() const override { return isSwitch; }
    Processor& owner; int slot = 0; std::atomic<int> raw { 0 }, last { 0 }; std::atomic<bool> tell { false };
private:
    mx::Ref ref; std::atomic<int> lo { 0 }, hi { 1 }, def { 0 }; std::atomic<bool> isSwitch { false }; std::atomic<float> value { 0 }; juce::SpinLock lock;
};

class Processor : public juce::AudioProcessor, public mx::Brain, private juce::Timer
{
public:
    static constexpr int kFree = 128;
    Processor() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)), Brain(theData())
    {
        const auto fixed = [this](const char* block, int off, const juce::String& name, int part = 0) { mx::Ref r; r.param = theData().find(block, off); if (!r.ok()) { jassertfalse; return; } r.i.p = uint8_t(part); addLane(juce::String(block) + "_" + juce::String(off) + (part || juce::String(block).startsWith("p") ? "_" + juce::String(part + 1) : juce::String()), name, r); };
        const auto by = [&](const char* block, const char* pn, const juce::String& name, int part = 0) { const int i = theData().find(block, std::string(pn)); jassert(i >= 0); if (i >= 0) fixed(block, theData().params[size_t(i)].off, name, part); };
        by("sk", "Super Knob Value", "Super Knob"); for (int k = 0; k < 8; ++k) fixed("ctl", 0x20 + 2 * k, "Knob " + juce::String(k + 1)); by("com2", "Scene Select", "Scene"); by("com2", "Performance Volume", "Volume"); by("com2", "Performance Pan", "Pan"); by("com2", "Reverb Return", "Reverb Return"); by("com2", "Variation Return", "Variation Return");
        for (auto& q : std::vector<std::pair<const char*, const char*>> { { "Cutoff Frequency", "Cutoff" }, { "Resonance", "Resonance" }, { "FEG Depth", "FEG Depth" }, { "FEG Attack Time", "FEG Attack" }, { "FEG Decay Time", "FEG Decay" }, { "FEG Release Time", "FEG Release" }, { "AEG Attack Time", "AEG Attack" }, { "AEG Decay Time", "AEG Decay" }, { "AEG Sustain Level", "AEG Sustain" }, { "AEG Release Time", "AEG Release" }, { "Portamento Time", "Portamento Time" } }) by("com2", q.first, q.second);
        by("com1", "Portamento Switch", "Portamento"); by("com1", "Arpeggio Master Switch", "Arp Master"); by("com1", "Motion Seq Master Switch", "Motion Seq Master");
        for (int p = 0; p < 16; ++p)
        {
            const juce::String n = "Part " + juce::String(p + 1) + " "; for (const char* k : { "Volume", "Pan", "Reverb Send", "Variation Send", "Dry Level" }) by("p2", k, n + k, p); by("p1", "Mute Switch", n + "Mute", p);
            for (auto& q : std::vector<std::pair<const char*, const char*>> { { "Filter Cutoff Frequency", "Cutoff" }, { "Filter Resonance/ Width", "Resonance" }, { "FEG Depth", "FEG Depth" }, { "FEG Attack Time", "FEG Attack" }, { "FEG Decay Time", "FEG Decay" }, { "FEG Sustain Level", "FEG Sustain" }, { "FEG Release Time", "FEG Release" }, { "AEG Attack Time", "AEG Attack" }, { "AEG Decay Time", "AEG Decay" }, { "AEG Sustain Level", "AEG Sustain" }, { "AEG Release Time", "AEG Release" } }) by("p2", q.first, n + q.second, p);
            for (int k = 0; k < 8; ++k) fixed("p2", 0x38 + 2 * k, n + "Knob " + juce::String(k + 1), p);
            for (auto& q : std::vector<std::pair<const char*, const char*>> { { "Note Shift", "Note Shift" }, { "Detune", "Detune" }, { "Portamento Time", "Portamento Time" }, { "3-band EQ Low Gain", "EQ Low" }, { "3-band EQ Mid Gain", "EQ Mid" }, { "3-band EQ High Gain", "EQ High" } }) by("p3", q.first, n + q.second, p);
            by("p1", "Insertion FX A Switch", n + "Insertion A", p); by("p1", "Insertion FX B Switch", n + "Insertion B", p); by("p1", "Part Arp Switch", n + "Arp", p); by("p1", "Motion Seq Part Switch", n + "Motion Seq", p);
        }
        fixedLanes = int(lanes.size()); for (int i = 0; i < kFree; ++i) { addLane("free_" + juce::String(i + 1), "Free " + juce::String(i + 1), {}); lanes.back()->slot = i + 1; }
        for (int i = 0; i < fixedLanes; ++i) byKey[key(lanes[size_t(i)]->target())] = i;
        link.onReceive = [this](const juce::uint8* d, int n) { fromSynth(d, n); }; notesPort.onReceive = link.onReceive;
        link.collect = [this](juce::MidiBuffer& m) { collect(m); };
        useMine(); notifyAll(); startTimerHz(60);
    }
    ~Processor() override { stopTimer(); link.close(); notesPort.close(); sound.close(); }
    juce::CriticalSection guard;   // the sound and the window's data: message thread, and the DAW's save and load calls

    // ----- from the DAW: automation. A small thread turns it into messages every millisecond, also while the window is closed. -----
    void touched() { anyDirty = true; }
    void collect(juce::MidiBuffer& m)
    {
        if (anyDirty.exchange(false)) for (auto* l : lanes) { const int v = l->raw.load(); if (v == l->last.load()) continue; const auto r = l->target(); if (!r.ok()) { l->last = v; continue; } l->last = v; l->tell = true; anyTell = true; out.push(messageFor(r, v), key(r), cpuGap); }
        const double now = juce::Time::getMillisecondCounterHiRes(); for (int k = 0; k < 8 && now >= nextOut; ++k) { mx::Outbox::M q; if (!out.pop(q)) break; if (q.b.empty()) continue; if (q.b[0] < 0xF0 && notesPort.connected()) notesPort.at(now, q.b.data(), int(q.b.size())); else m.addEvent(q.b.data(), int(q.b.size()), 0); nextOut = std::max(now - 3.0, nextOut) + double(q.gap); }
    }
    void fromSynth(const juce::uint8* d, int n)   // MIDI threads
    {
        if (n < 1 || d[0] >= 0xF8) return; if (d[0] == 0xF0) { const juce::ScopedLock l(inLock); if (inbox.size() < 20000) inbox.push_back(mx::Bytes(d, d + n)); return; }
        const int k = d[0] & 0xF0; if (k == 0xC0 || (k == 0xB0 && (d[1] == 0 || d[1] == 32))) { const juce::ScopedLock l(inLock); inbox.push_back(mx::Bytes(d, d + n)); return; }
        if (n > 3 || n < 2) return; if (k == 0x90 || k == 0x80) lit[size_t(d[1] & 127)] = k == 0x90 && d[2] > 0; int a, na, b, nb; fromKeys.prepareToWrite(1, a, na, b, nb); if (na + nb < 1) return; played[size_t(na ? a : b)] = { d[0], d[1], n > 2 ? d[2] : juce::uint8(0) }; fromKeys.finishedWrite(1);
    }
    // ----- audio -----
    void prepareToPlay(double sr, int) override { soundTried = false; rate = sr; meter.prepare(sr); }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override { const auto o = l.getMainOutputChannelSet(); return l.getMainInputChannelSet().isDisabled() && (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono()); }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals nd; audio.clear(); if (auto* ph = getPlayHead()) if (const auto p = ph->getPosition()) if (const auto t = p->getBpm()) hostTempo = *t;
        auto& port = notesPort.connected() ? notesPort : link; const bool play = notes && port.connected(); const double now = juce::Time::getMillisecondCounterHiRes(), ms = 1000.0 / juce::jmax(1.0, getSampleRate());
        for (const auto meta : midi)
        {
            if (meta.numBytes < 2 || meta.numBytes > 3 || meta.data[0] >= 0xF0) continue; juce::uint8 d[3] = { meta.data[0], meta.data[1], meta.numBytes > 2 ? meta.data[2] : juce::uint8(0) }; const int kind = d[0] & 0xF0, ch = d[0] & 15;
            if (kind == 0xB0) { const int c = ch << 7 | d[1]; if (learning.load()) { learnedCc = c; learning = false; } if (learnt[size_t(c)].load()) { int a, na, b, nb; ccFifo.prepareToWrite(1, a, na, b, nb); if (na + nb > 0) { ccs[size_t(na ? a : b)] = c << 8 | d[2]; ccFifo.finishedWrite(1); } continue; } }
            if (kind == 0x90 || kind == 0x80) lit[size_t(d[1])] = kind == 0x90 && d[2] > 0; if (!play) continue; const double due = now + meta.samplePosition * ms;
            if (!mpe || mpeCount < 2) { port.at(due, d, meta.numBytes); continue; }
            // MPE: channels 2 to 16 play the copies in turn; channel 1 speaks to all of them. The synth bends up to 24 semitones, MPE keyboards count 48.
            if (kind == 0xE0) { const int v = juce::jlimit(0, 16383, 8192 + ((d[2] << 7 | d[1]) - 8192) * (ch == 0 ? 1 : 2)); d[1] = juce::uint8(v & 127); d[2] = juce::uint8(v >> 7); }
            if (ch == 0 && kind != 0x90 && kind != 0x80) { for (int i = 0; i < mpeCount; ++i) { d[0] = juce::uint8(kind | (mpeBase + i)); port.at(due, d, meta.numBytes); } continue; }
            d[0] = juce::uint8(kind | (mpeBase + (ch == 0 ? 0 : (ch - 1) % mpeCount))); port.at(due, d, meta.numBytes);
        }
        midi.clear(); while (fromKeys.getNumReady() > 0) { int a, na, b, nb; fromKeys.prepareToRead(1, a, na, b, nb); const auto e = played[size_t(na ? a : b)]; fromKeys.finishedRead(1); midi.addEvent(e.data(), (e[0] & 0xF0) == 0xD0 ? 2 : 3, 0); }
        sound.addTo(audio); meter.add(audio);
    }
    // ----- names and settings the DAW asks for -----
    const juce::String getName() const override { return "MODX M Controller"; } bool acceptsMidi() const override { return true; } bool producesMidi() const override { return true; } bool isMidiEffect() const override { return false; } bool supportsMPE() const override { return true; } double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram(int) override {} const juce::String getProgramName(int) override { return {}; } void changeProgramName(int, const juce::String&) override {}
    bool hasEditor() const override { return true; } juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation(juce::MemoryBlock& dest) override
    {
        const juce::ScopedLock l(guard); juce::XmlElement x("STATE"); x.setAttribute("v", 3); if (perf().mem.size() > 4) { const auto b = state(); juce::MemoryOutputStream z; { juce::GZIPCompressorOutputStream g(z, 6); g.write(b.data(), b.size()); } x.setAttribute("sound", juce::Base64::toBase64(z.getData(), z.getDataSize())); }
        juce::String s; for (auto* p : lanes) if (p->slot && p->target().ok()) s << p->slot << "=" << juce::String(mx::App::pack(p->target())) << ";"; x.setAttribute("slots", s); s.clear(); for (auto& q : learnedTo) s << q.first << "=" << juce::String(mx::App::pack(q.second)) << ";"; x.setAttribute("learned", s);
        x.setAttribute("port", midiChoice); x.setAttribute("usb", soundChoice); x.setAttribute("device_number", device + 1); x.setAttribute("follow", follow); x.setAttribute("autoread", autoread); x.setAttribute("notes", notes); x.setAttribute("bubbles", bubbles); x.setAttribute("recall", recall); x.setAttribute("tempo_sync", num("temposync") > 0); x.setAttribute("mpe", mpe); x.setAttribute("mpe_base", mpeBase); x.setAttribute("mpe_count", mpeCount); x.setAttribute("complete", complete); x.setAttribute("bank", curBank); x.setAttribute("no", curNo); if (editorWidth > 0) x.setAttribute("editor_w", editorWidth); copyXmlToBinary(x, dest);
    }
    void setStateInformation(const void* data, int size) override   // tolerant: anything unknown or broken is skipped
    {
        if (data == nullptr || size <= 0) return; auto x = getXmlFromBinary(data, size); if (!x || !x->hasTagName("STATE")) return; const juce::ScopedLock l(guard);
        device = juce::jlimit(0, 15, x->getIntAttribute("device_number", 1) - 1); follow = x->getBoolAttribute("follow", true); autoread = x->getBoolAttribute("autoread", true); notes = x->getBoolAttribute("notes", true); bubbles = x->getBoolAttribute("bubbles", true); recall = x->getBoolAttribute("recall", true); if ((num("temposync") > 0) != x->getBoolAttribute("tempo_sync", false)) cmd("temposync"); mpeBase = juce::jlimit(0, 14, x->getIntAttribute("mpe_base")); mpeCount = juce::jlimit(0, 16 - mpeBase, x->getIntAttribute("mpe_count")); mpe = x->getBoolAttribute("mpe") && mpeCount > 1; editorWidth = juce::jlimit(0, 20000, x->getIntAttribute("editor_w"));
        if (x->getStringAttribute("port") != midiChoice) { midiChoice = x->getStringAttribute("port"); link.close(); } if (x->getStringAttribute("usb") != soundChoice) { soundChoice = x->getStringAttribute("usb"); soundTried = false; }
        for (auto* p : lanes) if (p->slot) p->point({}); for (auto& q : juce::StringArray::fromTokens(x->getStringAttribute("slots"), ";", "")) { const int i = q.getIntValue(); const auto r = safe(q.fromFirstOccurrenceOf("=", false, false)); if (i >= 1 && i <= kFree && r.ok()) lanes[size_t(fixedLanes + i - 1)]->point(r); } remap();
        learnedTo.clear(); for (auto& a : learnt) a = false; for (auto& q : juce::StringArray::fromTokens(x->getStringAttribute("learned"), ";", "")) { const int c = q.getIntValue(); const auto r = safe(q.fromFirstOccurrenceOf("=", false, false)); if (c >= 0 && c < 2048 && r.ok()) { learnedTo[c] = r; learnt[size_t(c)] = true; } }
        juce::MemoryOutputStream z; if (juce::Base64::convertFromBase64(z, x->getStringAttribute("sound")) && z.getDataSize() > 10)
        {
            juce::MemoryInputStream in(z.getData(), z.getDataSize(), false); juce::GZIPDecompressorInputStream g(in); juce::MemoryBlock b; g.readIntoMemoryBlock(b, 16 << 20); mx::Brain t(theData()); if (t.addFile("project", toBytes(b), 100, -1, true) && !t.perf().mem.empty() && (x->hasAttribute("complete") ? x->getBoolAttribute("complete") : !t.lacksParts(t.perf().mem))) { load(t.perf().mem, false); waiting = recall; loaded = true; }
        }
        else for (int i = 0; i < x->getNumAttributes(); ++i) { const auto n = x->getAttributeName(i); if (!n.startsWith("s_") || n.length() != 10) continue; const auto h = juce::uint32(n.substring(2).getHexValue32()); const auto r = locate(mx::addr4(int(h >> 24), int(h >> 16 & 127), int(h >> 8 & 127), int(h & 127))); if (r.ok()) perf().set(r, perf().par(r.param).clamp(x->getAttributeValue(i).getIntValue())); }   // projects saved with version 0.2
        curBank = x->getIntAttribute("bank", -1); curNo = juce::jlimit(0, 20000, x->getIntAttribute("no")); notifyAll(); mustDraw = true;
    }
    mx::Ref safe(const juce::String& s) const { auto r = mx::App::unpack(s.toStdString()); if (r.param >= int(theData().params.size())) r.param = -1; return r; }

    // ----- Brain asks the platform -----
    void moved(const mx::Ref& r, int v) override { const auto i = byKey.find(key(r)); if (i != byKey.end()) lanes[size_t(i->second)]->show(v); mustDraw = true; }
    void gesture(const mx::Ref& r, bool on) override { const auto i = byKey.find(key(r)); if (i == byKey.end()) return; auto* l = lanes[size_t(i->second)]; if (on) l->beginChangeGesture(); else l->endChangeGesture(); }
    void notifyAll() override { for (auto* l : lanes) { const auto r = l->target(); if (r.ok()) l->show(perf().get(r)); } mustDraw = true; }
    int slotOf(const mx::Ref& r) override { const auto i = byKey.find(key(r)); return i == byKey.end() ? 0 : lanes[size_t(i->second)]->slot; }
    void saveBytes(const std::string& n, const mx::Bytes& b) override
    {
        const auto dir = dataFolder().getChildFile("sounds"); dir.createDirectory(); chooser = std::make_unique<juce::FileChooser>("Save", dir.getChildFile(legal(n) + ".syx"), "*.syx"); chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this, b](const juce::FileChooser& c) { auto f = c.getResult(); if (f == juce::File()) return; f = f.withFileExtension("syx"); say(f.replaceWithData(b.data(), b.size()) ? "Saved " + f.getFileName().toStdString() : "Could not write the file", !f.existsAsFile()); if (f.isAChildOf(dataFolder().getChildFile("sounds"))) scanFiles(); });
    }
    void keep(int bank, int no, const std::string& n, const mx::Bytes& b) override { const auto dir = dataFolder().getChildFile("library/User " + juce::String(bank)); dir.createDirectory(); const auto pre = juce::String(no + 1).paddedLeft('0', 3); for (auto& f : dir.findChildFiles(juce::File::findFiles, false, pre + " *.syx")) f.deleteFile(); dir.getChildFile(pre + " " + legal(n) + ".syx").replaceWithData(b.data(), b.size()); }
    static juce::String stamp_() { return juce::Time::getCurrentTime().formatted("%Y-%m-%d %H.%M.%S "); }
    bool safety(const std::string& n, const mx::Bytes& b) override { const auto dir = dataFolder().getChildFile("Safety copies"); dir.createDirectory(); return dir.getChildFile(stamp_() + legal(n) + ".syx").replaceWithData(b.data(), b.size()); }
    void report(const std::string& t) override { const auto dir = dataFolder().getChildFile("Reports"); dir.createDirectory(); const auto f = dir.getChildFile(stamp_() + "MODX M check.txt"); f.replaceWithText(juce::String(t)); juce::MessageManager::callAsync([f] { if (juce::SystemStats::getEnvironmentVariable("MX_TEST", {}).isNotEmpty()) return; f.revealToUser(); }); }
    void scanFiles() { while (!sounds().empty()) { bool any = false; const auto all = sounds(); for (auto& s : all) if (s.bank == 100) { forget(100, s.no); any = true; break; } if (!any) break; } todo.clear(); for (auto& f : dataFolder().getChildFile("sounds").findChildFiles(juce::File::findFiles, true, "*.syx;*.mid")) todo.push_back({ f, 100, -1 }); }
    void openLibrary() { if (libraryRead) return; libraryRead = true; favText(dataFolder().getChildFile("favourites.txt").loadFileAsString().toStdString()); kindText(dataFolder().getChildFile("preset-types.txt").loadFileAsString().toStdString()); for (auto& f : dataFolder().getChildFile("sounds").findChildFiles(juce::File::findFiles, true, "*.syx;*.mid")) todo.push_back({ f, 100, -1 }); for (int b = 1; b < 6; ++b) for (auto& f : dataFolder().getChildFile("library/User " + juce::String(b)).findChildFiles(juce::File::findFiles, false, "*.syx")) { const int n = f.getFileName().getIntValue(); if (n >= 1 && n <= 128) todo.push_back({ f, b, n - 1 }); } }
    void platform(const std::string& c, int a, int b, const std::string& s) override
    {
        if (c == "key") { const juce::uint8 d[3] = { juce::uint8(b ? 0x90 : 0x80), juce::uint8(a & 127), juce::uint8(b & 127) }; auto& p = notesPort.connected() ? notesPort : link; if (p.connected()) p.at(juce::Time::getMillisecondCounterHiRes(), d, 3); lit[size_t(a & 127)] = b > 0; }
        else if (c == "slot") { const auto r = safe(s); if (!r.ok()) return; for (int i = fixedLanes; i < int(lanes.size()); ++i) if (!lanes[size_t(i)]->target().ok()) { lanes[size_t(i)]->point(r); lanes[size_t(i)]->show(perf().get(r)); remap(); updateHostDisplay(ChangeDetails().withParameterInfoChanged(true)); say("In the DAW it is now \"" + lanes[size_t(i)]->getName(64).toStdString() + "\""); return; } say("All 128 free lanes are in use", true); }
        else if (c == "unslot") { if (a >= 1 && a <= kFree) { lanes[size_t(fixedLanes + a - 1)]->point({}); remap(); updateHostDisplay(ChangeDetails().withParameterInfoChanged(true)); } }
        else if (c == "learn") { toLearn = safe(s); learnedCc = -1; learning = true; say("Move a knob on your MIDI controller now (its track must feed this plugin)"); } else if (c == "forget") { const auto r = safe(s); for (auto i = learnedTo.begin(); i != learnedTo.end();) if (i->second == r) { learnt[size_t(i->first)] = false; i = learnedTo.erase(i); } else ++i; }
        else if (c == "load" || c == "sendbank") { chooser = std::make_unique<juce::FileChooser>("Open", dataFolder().getChildFile("sounds"), "*.syx;*.mid"); chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& q) { const auto f = q.getResult(); if (f != juce::File()) openFile(f); }); }
        else if (c == "folder") { const auto d = dataFolder().getChildFile("sounds"); d.createDirectory(); d.revealToUser(); } else if (c == "url") { static const char* u[] = { "https://github.com/SpeakingColors/modxm-controller-vst/blob/main/docs/modxm-controller-vst-manual.pdf", "https://github.com/SpeakingColors/modxm-controller-vst/releases", "https://ko-fi.com/studio87" }; juce::URL(u[juce::jlimit(0, 2, a)]).launchInDefaultBrowser(); }
        else if (c == "zoom") { if (onZoom) onZoom(a); } else if (c == "zoomdefault") { dataFolder().createDirectory(); const int pc = juce::roundToInt(100.0 * (editorWidth > 0 ? editorWidth : 1508) / 1508); say(sizeFile().replaceWithText(juce::String(pc)) ? "New windows and resets now use " + std::to_string(pc) + " %" : "The size could not be saved"); } else if (c == "kinds") { dataFolder().createDirectory(); dataFolder().getChildFile("preset-types.txt").replaceWithText(juce::String(kindText())); } else if (c == "readlog") { dataFolder().createDirectory(); dataFolder().getChildFile("read-log.txt").replaceWithText(juce::String(readText())); } else if (c == "favs") { dataFolder().createDirectory(); dataFolder().getChildFile("favourites.txt").replaceWithText(favText()); }
        else if (c == "port") { const auto all = mx::SynthPort::pairs(); midiChoice = a == 0 ? juce::String() : a <= int(all.size()) ? all[size_t(a - 1)].out.name : juce::String("off"); link.close(); notesPort.close(); online = false; probe = 0; story.seen.clear(); told.clear(); remember(); changed(); } else if (c == "soundin") { const auto all = mx::UsbSound::inputs(); soundChoice = a == 0 ? juce::String() : a <= all.size() ? all[a - 1] : juce::String("off"); soundTried = false; remember(); changed(); }
        else if (c == "toggle:bubbles") bubbles = !bubbles; else if (c == "toggle:recall") recall = !recall; else if (c == "toggle:dblreset") { dblReset = !dblReset; dataFolder().createDirectory(); dataFolder().getChildFile("double-click.txt").replaceWithText(dblReset ? "reset" : "type"); }
    }
    // The last MIDI port and sound input chosen here are the start of every new instance. A project keeps its own.
    static juce::File setupFile() { return dataFolder().getChildFile("my-setup.txt"); }
    void remember() const { dataFolder().createDirectory(); setupFile().replaceWithText("port=" + midiChoice + "\nsound=" + soundChoice + "\n"); }
    void useMine() { juce::StringArray l; l.addLines(setupFile().loadFileAsString()); for (auto& s : l) { if (s.startsWith("port=")) midiChoice = s.substring(5).trim(); if (s.startsWith("sound=")) soundChoice = s.substring(6).trim(); } }
    void changed() { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); }
    void openFile(const juce::File& f) { juce::MemoryBlock m; const juce::ScopedLock l(guard); if (f.getSize() > (32 << 20) || !f.loadFileAsData(m)) { say("Could not open the file", true); return; } if (!addFile(f.getFileNameWithoutExtension().toStdString(), toBytes(m), 100, -1, true)) say("There is no MODX M sound in that file", true); mustDraw = true; }
    std::string platInfo(const std::string& k, int) override
    {
        if (k == "version") return JucePlugin_VersionString; if (k == "zoom") return std::to_string(juce::roundToInt(100.0 * (editorWidth > 0 ? editorWidth : 1508) / 1508)) + "%"; if (k == "zoomdefault") return std::to_string(sizeWanted()) + "%";
        if (k == "status") return midiChoice == "off" ? "MIDI is off" : story.shut() ? "Port in use" : story.silent(ports) ? "No answer" : link.connected() ? "Asking the synth..." : busy ? "Port in use" : "Synth not found"; if (k == "portnote") return online ? std::string() : story.note(ports, midiChoice.isNotEmpty() && midiChoice != "off"); if (k == "portlist") return story.list(); if (k == "port") return (midiChoice.isEmpty() ? "Automatic" + (link.connected() ? ": " + link.name + (notesPort.connected() ? " and " + notesPort.name : juce::String()) : juce::String()) : midiChoice == "off" ? juce::String("Off") : midiChoice).toStdString();
        if (k == "ports") { juce::String s = juce::String(midiChoice.isEmpty() ? "*" : "") + "Automatic"; for (auto& p : mx::SynthPort::pairs()) s << "\n" << (p.out.name == midiChoice ? "*" : "") << p.out.name; return (s + "\n" + (midiChoice == "off" ? "*" : "") + "Off").toStdString(); }
        if (k == "soundname") return (soundChoice == "off" ? juce::String("Off") : sound.isOpen() ? sound.deviceName + ", " + juce::String(juce::roundToInt(sound.delayMs())) + " ms" : sound.error.isNotEmpty() ? sound.error : juce::String("Waiting")).toStdString(); if (k == "sounds") { juce::String s = juce::String(soundChoice.isEmpty() ? "*" : "") + "Automatic"; for (auto& n : mx::UsbSound::inputs()) s << "\n" << (n == soundChoice ? "*" : "") << n; return (s + "\n" + (soundChoice == "off" ? "*" : "") + "Off").toStdString(); }
        if (k == "log") return (juce::String(int(out.size())) + " messages waiting, " + (notesPort.connected() || link.number == 1 ? "notes go to port 1" : "port 1 is not open, notes go to " + (link.connected() ? link.name : juce::String("nothing")))).toStdString(); if (k == "peaktext") return meter.peakHold > -90 ? juce::String(meter.peakHold, 1).toStdString() + " dB" : "-"; if (k == "lufs") { const float v = meter.loudness(); return v > -70 ? juce::String(v, 1).toStdString() + " LUFS" : "-"; } if (k == "width") return std::to_string(juce::roundToInt(meter.width * 100)) + " %"; if (k == "delay") return sound.isOpen() ? std::to_string(juce::roundToInt(sound.delayMs())) + " ms" : "-";
        if (k.compare(0, 8, "learned:") == 0) { const auto r = safe(k.substr(8)); for (auto& q : learnedTo) if (q.second == r) return "CC " + std::to_string(q.first & 127) + ", channel " + std::to_string((q.first >> 7) + 1); } return {};
    }
    float platNum(const std::string& k, int i) override { if (k == "online") return busy || midiChoice == "off" || story.shut() || story.silent(ports) ? -1.f : 0.f; if (k == "lit") return lit[size_t(i & 127)].load(); if (k == "sound") return sound.isOpen(); if (k == "bubbles") return bubbles; if (k == "dblreset") return dblReset; if (k == "recall") return recall; if (k == "scope") return meter.scope(i); if (k == "peak") return meter.peak[size_t(i & 1)]; if (k == "spec") return meter.spec[size_t(juce::jlimit(0, 239, i))]; return 0; }

    // Levels, waveform and spectrum of what comes out, for the window
    struct Meter
    {
        static constexpr int kN = 1 << 13; std::array<std::atomic<float>, kN> l {}, r {}; std::atomic<int> at { 0 }; std::array<float, 240> spec {}; std::array<float, 2> peak { -100, -100 }; float peakHold = -100, width = 0; double sr = 48000; std::array<std::atomic<float>, 32> blocks {}; std::atomic<int> blockAt { 0 }; struct Bq { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; double z[2][2] {}; double run(int c, double x) { const double y = b0 * x + z[c][0]; z[c][0] = b1 * x - a1 * y + z[c][1]; z[c][1] = b2 * x - a2 * y; return y; } } hs, hp; double sum = 0; int count = 0; juce::dsp::FFT fft { 13 }; std::vector<float> buf = std::vector<float>(size_t(kN) * 2), win = std::vector<float>(size_t(kN)); juce::uint32 lastRun = 0; std::atomic<bool> silent { true };
        void prepare(double s)
        {
            sr = s; for (int i = 0; i < kN; ++i) win[size_t(i)] = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * float(i) / float(kN)); { const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196, K = std::tan(juce::MathConstants<double>::pi * f0 / s), Vh = std::pow(10.0, G / 20), Vb = std::pow(Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K; hs = {}; hs.b0 = (Vh + Vb * K / Q + K * K) / a0; hs.b1 = 2 * (K * K - Vh) / a0; hs.b2 = (Vh - Vb * K / Q + K * K) / a0; hs.a1 = 2 * (K * K - 1) / a0; hs.a2 = (1 - K / Q + K * K) / a0; } { const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan(juce::MathConstants<double>::pi * f0 / s), a0 = 1 + K / Q + K * K; hp = {}; hp.b0 = 1; hp.b1 = -2; hp.b2 = 1; hp.a1 = 2 * (K * K - 1) / a0; hp.a2 = (1 - K / Q + K * K) / a0; } for (auto& b : blocks) b = 0; sum = 0; count = 0;
        }
        void add(const juce::AudioBuffer<float>& a) { const int n = a.getNumSamples(), ch = a.getNumChannels(); if (ch < 1) return; const float* x = a.getReadPointer(0); const float* y = ch > 1 ? a.getReadPointer(1) : x; int p = at.load(std::memory_order_relaxed); float top = 0; for (int i = 0; i < n; ++i) { l[size_t(p)].store(x[i], std::memory_order_relaxed); r[size_t(p)].store(y[i], std::memory_order_relaxed); p = (p + 1) & (kN - 1); top = std::max({ top, std::abs(x[i]), std::abs(y[i]) }); const double u = hp.run(0, hs.run(0, x[i])), v = hp.run(1, hs.run(1, y[i])); sum += u * u + v * v; if (++count >= int(sr * 0.1)) { const int b = blockAt.load(std::memory_order_relaxed); blocks[size_t(b)] = float(sum / count); blockAt = (b + 1) & 31; sum = 0; count = 0; } } at = p; if (top > 1.0e-5f) silent = false; }
        float loudness() const { double s = 0; int b = blockAt.load(); for (int i = 0; i < 30; ++i) { b = (b + 31) & 31; s += double(blocks[size_t(b)].load()); } s /= 30; return s > 1.0e-10 ? float(-0.691 + 10 * std::log10(s)) : -100; }
        float scope(int i) const { return (l[size_t((at.load() - (64 - i) * 8) & (kN - 1))].load() + r[size_t((at.load() - (64 - i) * 8) & (kN - 1))].load()) * 0.5f; }
        void run(bool full)   // message thread, a few times a second
        {
            const int e = at.load(); const auto now = juce::Time::getMillisecondCounter(); const float dt = lastRun ? float(juce::jmin(200u, now - lastRun)) / 1000 : 0.05f; lastRun = now; float p[2] = { 0, 0 }; double sl = 0, sr2 = 0, slr = 0; const int m = juce::jlimit(256, kN - 1, int(sr * dt) + 64); for (int i = 1; i <= m; ++i) { const float a = l[size_t((e - i) & (kN - 1))].load(std::memory_order_relaxed), b = r[size_t((e - i) & (kN - 1))].load(std::memory_order_relaxed); p[0] = std::max(p[0], std::abs(a)); p[1] = std::max(p[1], std::abs(b)); sl += a * a; sr2 += b * b; slr += a * b; }
            for (int c = 0; c < 2; ++c) { const float d = p[c] > 1.0e-6f ? 20 * std::log10(p[c]) : -100; peak[size_t(c)] = std::max(d, peak[size_t(c)] - 26 * dt); if (d > peakHold) { peakHold = d; } } peakHold = std::max(-100.0f, peakHold - 2 * dt); const double q = std::sqrt(sl * sr2); width = float(width * 0.85 + 0.15 * (q > 1e-9 ? juce::jlimit(0.0, 1.0, (1 - slr / q)) : 0.0)); if (!full) return;
            for (int i = 0; i < kN; ++i) buf[size_t(i)] = (l[size_t((e + i) & (kN - 1))].load(std::memory_order_relaxed) + r[size_t((e + i) & (kN - 1))].load(std::memory_order_relaxed)) * 0.5f * win[size_t(i)]; std::fill(buf.begin() + kN, buf.end(), 0.0f); fft.performFrequencyOnlyForwardTransform(buf.data(), true);
            for (int i = 0; i < 240; ++i) { const double f0 = 20 * std::pow(1000.0, (i - 0.5) / 239), f1 = 20 * std::pow(1000.0, (i + 0.5) / 239), hz = sr / kN; double v = 0; const int a = int(f0 / hz), b = int(f1 / hz); if (b > a + 1) { for (int k = a + 1; k <= std::min(b, kN / 2 - 1); ++k) v = std::max(v, double(buf[size_t(k)])); } else { const double t = 0.5 * (f0 + f1) / hz; const int k = std::min(int(t), kN / 2 - 2); v = buf[size_t(k)] * (1 - (t - k)) + buf[size_t(k) + 1] * (t - k); } const float d = v > 1e-9 ? float(20 * std::log10(v * 4 / kN)) : -120.0f; auto& s = spec[size_t(i)]; s = d > s ? s + (d - s) * 0.6f : std::max(d, s - 40 * dt); }
        }
    } meter;
    mx::PortStory story; size_t ports = 0; std::string told;
    mx::SynthPort link, notesPort; mx::UsbSound sound; juce::String midiChoice, soundChoice; std::function<void(int)> onZoom; static juce::File sizeFile() { return dataFolder().getChildFile("window-size.txt"); } static int sizeSaved() { const int v = sizeFile().existsAsFile() ? sizeFile().loadFileAsString().getIntValue() : 0; return v >= 40 && v <= 300 ? v : 0; } static int sizeWanted() { const int v = sizeSaved(); return v ? v : 100; } bool dblReset = dataFolder().getChildFile("double-click.txt").loadFileAsString().trim() == "reset"; bool bubbles = true, recall = true, loaded = false, waiting = false; int editorWidth = 0; std::atomic<bool> mustDraw { true }; std::vector<Lane*> lanes; int fixedLanes = 0; bool testing = false; std::array<std::atomic<bool>, 128> lit {};
    void step(double ms) { const juce::ScopedLock l(guard); work(ms); }   // tests drive the clock themselves
private:
    void addLane(const juce::String& id, const juce::String& n, const mx::Ref& r) { auto p = std::make_unique<Lane>(*this, id, n, r); lanes.push_back(p.get()); addParameter(p.release()); }
    void remap() { byKey.clear(); for (int i = int(lanes.size()) - 1; i >= 0; --i) { const auto r = lanes[size_t(i)]->target(); if (r.ok()) byKey[key(r)] = i; } }
    void timerCallback() override { if (testing) return; const juce::ScopedTryLock l(guard); if (!l.isLocked()) return; const double now = juce::Time::getMillisecondCounterHiRes(); work(juce::jlimit(0.0, 200.0, now - lastTick)); lastTick = now; }
    void work(double ms)
    {
        std::vector<mx::Bytes> in; { const juce::ScopedLock l(inLock); in.swap(inbox); } for (auto& b : in) receive(b.data(), b.size()); if (!in.empty()) mustDraw = true;
        if (anyTell.exchange(false)) for (auto* l : lanes) if (l->tell.exchange(false)) { const auto r = l->target(); if (r.ok()) { mirror(r, l->raw.load()); mustDraw = true; } }
        if (learnedCc.load() >= 0 && toLearn.ok()) { const int c = learnedCc.exchange(-1); learnedTo[c] = toLearn; learnt[size_t(c)] = true; say("Learned: CC " + std::to_string(c & 127) + " moves it"); toLearn = {}; changed(); mustDraw = true; }
        while (ccFifo.getNumReady() > 0) { int a, na, b, nb; ccFifo.prepareToRead(1, a, na, b, nb); const int q = ccs[size_t(na ? a : b)]; ccFifo.finishedRead(1); const auto i = learnedTo.find(q >> 8); if (i == learnedTo.end()) continue; const auto& p = perf().par(i->second.param); set(i->second, p.lo + int(std::lround((q & 127) / 127.0 * (p.hi - p.lo)))); }
        setTempo(hostTempo.load()); tick(ms); const bool was = wasOnline; wasOnline = online; if (online != was) mustDraw = true; if (online && !was) { if (waiting && loaded) { waiting = false; sendAll(); say("The project's sound went to the synth"); } else if (!loaded || autoread) { read(); loaded = true; } } if (num("message") >= 0 && info("message") != lastMessage) { lastMessage = info("message"); mustDraw = true; }
        for (int k = 0; k < 6 && !todo.empty(); ++k) { const auto t = todo.back(); todo.pop_back(); juce::MemoryBlock m; if (t.f.getSize() < (32 << 20) && t.f.loadFileAsData(m)) addFile(t.f.getFileNameWithoutExtension().toStdString(), toBytes(m), t.bank, t.no, false, todo.empty()); else if (todo.empty()) refreshList(); mustDraw = true; }
        slow += ms; if (slow > 500) { slow = 0; if (!testing) keepConnected(); }
    }
    // Finds the synth: opens its editor port and waits for an answer; without one it tries the next port. Twice a second.
    void keepConnected()
    {
        if (rate > 0 && !soundTried) { soundTried = true; if (soundChoice == "off") { sound.close(); sound.error.clear(); } else sound.open(soundChoice, rate, getBlockSize()); mustDraw = true; }
        const auto list = juce::MidiOutput::getAvailableDevices(); juce::String sig; for (auto& q : list) sig << q.identifier << "|"; const bool other = sig != midiSig; midiSig = sig; if (soundChoice != "off" && soundTried && rate > 0 && (sound.lost() || (other && !sound.isOpen()))) soundTried = false;
        if (midiChoice == "off") return; if (other && link.connected() && !link.stillThere()) { link.close(); notesPort.close(); online = false; }
        if (online || other) { story.seen.clear(); told.clear(); }
        if (link.connected() && !online && !checking() && ++unanswered >= 6) { unanswered = 0; story.seen[link.number] = mx::PortStory::Silent; mustDraw = true; link.close(); notesPort.close(); ++probe; }
        if (!link.connected()) { const auto all = mx::SynthPort::pairs(); ports = midiChoice.isNotEmpty() ? 1 : all.size(); if (all.empty()) { busy = false; return; } bool any = false; for (size_t k = 0; k < all.size() && !any; ++k) { const auto& p = all[(size_t(probe) + k) % all.size()]; if (midiChoice.isNotEmpty() && p.out.name != midiChoice) continue; out.clear(); any = link.open(p); unanswered = 0; if (!any) story.seen[p.number] = mx::PortStory::Shut; else if (story.seen.count(p.number) && story.seen[p.number] == mx::PortStory::Shut) story.seen.erase(p.number); } if (busy == any) mustDraw = true; busy = !any; }
        if (const auto t = story.note(ports, midiChoice.isNotEmpty() && midiChoice != "off"); !online && !t.empty() && t != told) { told = t; say(t, true); mustDraw = true; }
        if (link.connected() && online && link.number != 1 && !notesPort.connected() && ++noteWait >= 2) { noteWait = 0; for (auto& p : mx::SynthPort::pairs()) if (p.number == 1) { notesPort.open(p); break; } }
    }
    struct Todo { juce::File f; int bank, no; }; std::vector<Todo> todo; std::unique_ptr<juce::FileChooser> chooser; std::unordered_map<uint64_t, int> byKey; std::map<int, mx::Ref> learnedTo; mx::Ref toLearn; std::array<std::atomic<bool>, 2048> learnt {}; std::atomic<bool> learning { false }, anyDirty { false }, anyTell { false }; std::atomic<int> learnedCc { -1 }; std::atomic<double> hostTempo { 0 }; juce::CriticalSection inLock; std::vector<mx::Bytes> inbox; juce::AbstractFifo fromKeys { 1024 }, ccFifo { 512 }; std::array<std::array<juce::uint8, 3>, 1024> played {}; std::array<int, 512> ccs {}; double nextOut = 0, lastTick = juce::Time::getMillisecondCounterHiRes(), slow = 0, rate = 0; bool wasOnline = false, soundTried = false, busy = false, libraryRead = false; int unanswered = 0, probe = 0, noteWait = 0; juce::String midiSig; std::string lastMessage;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Processor)
};
void Lane::setValue(float v) { value = juce::jlimit(0.0f, 1.0f, v); const int r = rawOf(v); if (raw.exchange(r) != r || last.load() != r) owner.touched(); }
juce::String Lane::getName(int n) const { const auto r = target(); juce::String s = name; if (slot && r.ok()) { const auto& p = theData().params[size_t(r.param)]; const auto& b = theData().blocks[size_t(p.block)]; s = b.perPart() ? "P" + juce::String(r.i.p + 1) + " " : juce::String(); if (b.t[2] == "ee" || b.t[2] == "0o" || b.t[2] == "0f" || b.t[2] == "bb") s << r.i.u + 1 << " "; if (b.t[2] == "kk") s << juce::String(mx::Data::note(r.i.u + 24)) << " "; if (b.t[2][0] == 'L') s << "L" << r.i.l + 1 << " "; s << juce::String(mx::brief(p.name)); } return s.substring(0, juce::jmax(1, n)); }
juce::String Lane::getText(float v, int n) const { const auto r = target(); if (!r.ok()) return "-"; const auto& p = theData().params[size_t(r.param)]; const auto& f = p.fmt; if (f == "X" || f == "A") return juce::String(rawOf(v)).substring(0, juce::jmax(1, n)); return juce::String(theData().text(f, rawOf(v), p.lo, p.hi)).substring(0, juce::jmax(1, n)); }

// ----- the window -----
class Paint : public mx::Gfx
{
public:
    Paint() { f[0] = juce::Typeface::createSystemTypefaceFor(BinaryData::RobotoCondensedRegular_ttf, BinaryData::RobotoCondensedRegular_ttfSize); f[1] = juce::Typeface::createSystemTypefaceFor(BinaryData::RobotoCondensedMedium_ttf, BinaryData::RobotoCondensedMedium_ttfSize); f[2] = juce::Typeface::createSystemTypefaceFor(BinaryData::RobotoCondensedBold_ttf, BinaryData::RobotoCondensedBold_ttfSize); wood[0] = juce::ImageCache::getFromMemory(BinaryData::woodleft_jpg, BinaryData::woodleft_jpgSize); wood[1] = juce::ImageCache::getFromMemory(BinaryData::woodright_jpg, BinaryData::woodright_jpgSize); cat = juce::Drawable::createFromImageData(BinaryData::cathead_svg, size_t(BinaryData::cathead_svgSize)); }
    void use(juce::Graphics& q) { g = &q; view = q.getClipBounds().toFloat().expanded(1); }
    void fill(const mx::Rect& r, mx::Col c, float q) override { if (!sees(r)) return; g->setColour(juce::Colour(c)); if (q > 0) g->fillRoundedRectangle(R(r), std::min({ q, r.w / 2, r.h / 2 })); else g->fillRect(R(r)); }
    void grad(const mx::Rect& r, mx::Col a, mx::Col b, bool across, float q) override { if (!sees(r)) return; g->setGradientFill(juce::ColourGradient(juce::Colour(a), r.x, r.y, juce::Colour(b), across ? r.r() : r.x, across ? r.y : r.b(), false)); if (q > 0) g->fillRoundedRectangle(R(r), q); else g->fillRect(R(r)); }
    void frame(const mx::Rect& r, mx::Col c, float w, float q) override { if (!sees(r)) return; g->setColour(juce::Colour(c)); if (q > 0) g->drawRoundedRectangle(R(r).reduced(w / 2), q, w); else g->drawRect(R(r), w); }
    void line(float a, float b, float c, float d, mx::Col k, float w) override { if (!sees({ std::min(a, c) - w, std::min(b, d) - w, std::abs(a - c) + 2 * w, std::abs(b - d) + 2 * w })) return; g->setColour(juce::Colour(k)); g->drawLine(a, b, c, d, w); }
    void path(const std::vector<mx::Pt>& p, mx::Col c, float w, bool filled, mx::Col to) override { if (p.size() < 2) return; juce::Path q; q.preallocateSpace(int(p.size()) * 3 + 4); q.startNewSubPath(p[0].x, p[0].y); for (size_t i = 1; i < p.size(); ++i) q.lineTo(p[i].x, p[i].y); const auto b = q.getBounds(); if (!view.intersects(b.expanded(w + 1))) return; if (filled) { q.closeSubPath(); if (to) g->setGradientFill(juce::ColourGradient(juce::Colour(c), 0, b.getY(), juce::Colour(to), 0, b.getBottom(), false)); else g->setColour(juce::Colour(c)); g->fillPath(q); } else { g->setColour(juce::Colour(c)); g->strokePath(q, juce::PathStrokeType(w, juce::PathStrokeType::curved)); } }
    void arc(float x, float y, float r, float a, float b, mx::Col c, float w) override { if (!sees({ x - r - w, y - r - w, 2 * (r + w), 2 * (r + w) })) return; g->setColour(juce::Colour(c)); if (b - a > 6.28f) { g->drawEllipse(x - r, y - r, 2 * r, 2 * r, w); return; } juce::Path q; q.addCentredArc(x, y, r, r, 0, a, b, true); g->strokePath(q, juce::PathStrokeType(w)); }
    void circle(float x, float y, float r, mx::Col c) override { if (!sees({ x - r, y - r, 2 * r, 2 * r })) return; g->setColour(juce::Colour(c)); g->fillEllipse(x - r, y - r, 2 * r, 2 * r); }
    void text(const std::string& s, const mx::Rect& r, mx::Col c, float z, mx::Al al, int b) override
    {
        if (s.empty() || !sees({ r.x - 2, r.y - 4, r.w + 4, r.h + 8 })) return; const juce::String* t; { auto& e = cut[std::to_string(int(z * 10)) + char('0' + b) + std::to_string(int(r.w)) + s]; if (e.isEmpty()) { std::string q = s; if (width(q, z, b) > r.w + 0.5f) { while (q.size() > 1 && width(q + "...", z, b) > r.w) q.pop_back(); while (!q.empty() && q.back() == ' ') q.pop_back(); q += "..."; } e = juce::String(q); } t = &e; }
        g->setColour(juce::Colour(c)); g->setFont(font(z, b)); const float w = r.w + 4; const auto just = al == mx::Al::L ? juce::Justification::centredLeft : al == mx::Al::C ? juce::Justification::centred : juce::Justification::centredRight; g->drawText(*t, juce::Rectangle<float>(al == mx::Al::L ? r.x : al == mx::Al::C ? r.x - 2 : r.x - 4, r.y + z * 0.03f, w, r.h), just, false); if (cut.size() > 6000) cut.clear();
    }
    float width(const std::string& s, float z, int b) override { auto& e = wide[std::to_string(int(z * 10)) + char('0' + b) + s]; if (e == 0) e = juce::GlyphArrangement::getStringWidth(font(z, b), juce::String(s)) + 0.001f; const float v = e; if (wide.size() > 9000) wide.clear(); return v; }
    void push(const mx::Rect& r) override { g->saveState(); g->reduceClipRegion(R(r).getSmallestIntegerContainer()); } void pop() override { g->restoreState(); }
    void picture(int i, const mx::Rect& r) override { if (!sees(r)) return; if (i < 2) g->drawImage(wood[i], R(r)); else if (cat) cat->drawWithin(*g, R(r), juce::RectanglePlacement::centred, 1.0f); }
private:
    static juce::Rectangle<float> R(const mx::Rect& r) { return { r.x, r.y, std::max(0.0f, r.w), std::max(0.0f, r.h) }; } bool sees(const mx::Rect& r) const { return view.intersects(R(r)); }
    juce::Font font(float z, int b) { auto& e = fonts[int(z * 10) * 3 + b]; if (!e) e = std::make_unique<juce::Font>(juce::FontOptions(f[b]).withPointHeight(z)); return *e; }
    juce::Graphics* g = nullptr; juce::Rectangle<float> view; juce::Typeface::Ptr f[3]; juce::Image wood[2]; std::unique_ptr<juce::Drawable> cat; std::map<int, std::unique_ptr<juce::Font>> fonts; std::unordered_map<std::string, float> wide; std::unordered_map<std::string, juce::String> cut;
};
class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    static constexpr int W = mx::App::W + 2 * mx::App::Cheek, H = mx::App::H;
    explicit Editor(Processor& q) : AudioProcessorEditor(q), p(q), app(theData(), q), edge(this, getConstrainer())
    {
        { const juce::ScopedLock l(p.guard); app.algos = mx::loadAlgos(res(BinaryData::algo_tsv, BinaryData::algo_tsvSize)); p.openLibrary(); } setOpaque(true); setWantsKeyboardFocus(true); setResizable(true, false); getConstrainer()->setFixedAspectRatio(double(W) / H); setResizeLimits(W * 2 / 5, H * 2 / 5, W * 3, H * 3); addAndMakeVisible(edge);
        int w = p.editorWidth; if (w <= 0) if (const int mine = Processor::sizeSaved()) w = juce::roundToInt(W * mine / 100.0); if (w <= 0) { w = W; if (auto* s = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) { const auto a = s->userBounds; w = juce::jmin(int(W), int(a.getWidth() * 0.92), int((a.getHeight() - 90) * double(W) / H)); } } w = juce::jlimit(W * 2 / 5, W * 3, w); setSize(w, juce::roundToInt(w * double(H) / W)); ready = true; p.onZoom = [this](int pc) { zoom(pc); }; last = juce::Time::getMillisecondCounterHiRes(); startTimerHz(60);
    }
    ~Editor() override { p.onZoom = nullptr; const juce::ScopedLock l(p.guard); p.visible.clear(); }
    void paint(juce::Graphics& g) override
    {
        const juce::ScopedLock l(p.guard); const float s = scale(); g.addTransform(juce::AffineTransform::scale(s)); g.fillAll(juce::Colour(0xFF0B0C0F)); pen.use(g); pen.picture(0, { 0, 0, float(mx::App::Cheek), float(H) }); pen.picture(1, { float(W - mx::App::Cheek), 0, float(mx::App::Cheek), float(H) }); g.addTransform(juce::AffineTransform::translation(float(mx::App::Cheek), 0)); pen.use(g); app.bubbles = p.bubbles; app.draw(pen); p.visible = app.onScreen();
    }
    void resized() override { edge.setBounds(getLocalBounds()); if (ready) p.editorWidth = getWidth(); }
    void mouseMove(const juce::MouseEvent& e) override { const juce::ScopedLock l(p.guard); const auto q = at(e); app.move(q.x, q.y); again(); } void mouseExit(const juce::MouseEvent&) override { const juce::ScopedLock l(p.guard); app.move(-50, -50); again(); }
    void mouseDown(const juce::MouseEvent& e) override { const auto q = at(e); if ((q.x < 0 || q.x > mx::App::W) && e.getNumberOfClicks() > 1) { zoom(); return; } { const juce::ScopedLock l(p.guard); app.down(q.x, q.y, { e.mods.isShiftDown(), e.mods.isCtrlDown() || e.mods.isCommandDown(), e.mods.isPopupMenu() }, e.getNumberOfClicks()); } again(); }
    void mouseDrag(const juce::MouseEvent& e) override { const juce::ScopedLock l(p.guard); const auto q = at(e); app.move(q.x, q.y); app.drag(q.x, q.y, { e.mods.isShiftDown(), false, false }); again(); } void mouseUp(const juce::MouseEvent&) override { const juce::ScopedLock l(p.guard); app.up(); again(); }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { const float d = std::abs(w.deltaY) > std::abs(w.deltaX) ? w.deltaY : w.deltaX; if (d == 0) return; turn += w.isSmooth ? d * 6 : (d > 0 ? 1.0f : -1.0f); if (std::abs(turn) < 1) return; const juce::ScopedLock l(p.guard); const auto q = at(e); app.wheel(q.x, q.y, turn > 0 ? 1.f : -1.f); turn = 0; again(); }
    bool keyPressed(const juce::KeyPress& k) override { const juce::ScopedLock l(p.guard); int c = 0; if (k == juce::KeyPress::backspaceKey) c = 8; else if (k == juce::KeyPress::returnKey) c = 13; else if (k == juce::KeyPress::escapeKey) c = 27; else if (!k.getModifiers().isCommandDown() && !k.getModifiers().isAltDown()) c = int(k.getTextCharacter()); if (c == 0 || c > 126) return app.typing(); const bool u = app.key(c); again(); return u; }
    bool isInterestedInFileDrag(const juce::StringArray& f) override { return f[0].endsWithIgnoreCase(".syx") || f[0].endsWithIgnoreCase(".mid"); } void filesDropped(const juce::StringArray& f, int, int) override { for (auto& q : f) p.openFile(juce::File(q)); }
    mx::App& window() { return app; }
private:
    float scale() const { return float(getWidth()) / float(W); } mx::Pt at(const juce::MouseEvent& e) const { return { e.position.x / scale() - float(mx::App::Cheek), e.position.y / scale() }; }
    // The window draws its own text fields. While one is typed in, the plugin needs the keys; the rest of the time they are the DAW's.
    void again() { const bool t = app.typing(); if (t != typed) { typed = t; getProperties().set("keepsKeys", t); if (t) grabKeyboardFocus(); else giveAwayKeyboardFocus(); } if (app.dirty) repaint(); } bool typed = false; void zoom(int pc = 0) { int w = juce::roundToInt(W * (pc > 0 ? pc : p.sizeWanted()) / 100.0); if (auto* s = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds())) w = juce::jmin(w, int(s->userBounds.getWidth()) - 40); setSize(w, juce::roundToInt(w * double(H) / W)); }
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes(); const juce::ScopedTryLock l(p.guard); if (!l.isLocked()) return; app.tick(now - last); last = now; if (!isShowing()) return; bool all = app.dirty; for (int i = 0; i < 128 && !all; ++i) if (p.lit[size_t(i)].load() != litWas[size_t(i)]) { litWas[size_t(i)] = p.lit[size_t(i)].load(); all = true; }
        if (p.mustDraw.exchange(false) || p.num("busy") > 0) want = true; if (want && now - drawn > 33) all = true; if (all) { want = false; drawn = now; repaint(); return; }
        if (++frame % 3) return; const bool page = app.v.nav == 7 && app.drawer == 0; p.meter.run(page); if (page) { repaint(); return; } if (!p.meter.silent.load()) { const float s = scale(); repaint(juce::Rectangle<float>((mx::App::Cheek + 1000) * s, 9 * s, 100 * s, 36 * s).getSmallestIntegerContainer()); }
    }
    Processor& p; Paint pen; mx::App app; juce::ResizableBorderComponent edge; double last = 0, drawn = 0; float turn = 0; int frame = 0; bool want = false, ready = false; std::array<bool, 128> litWas {};
};
juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
