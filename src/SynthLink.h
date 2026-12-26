// The plugin's own connection to the MODX M, used inside a DAW. DAWs differ a lot in what MIDI a plugin may send (some drop
// SysEx completely), so the plugin opens the synth's MIDI port itself and fetches the synth's USB sound itself.
#pragma once
#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <algorithm>
#include <juce_audio_devices/juce_audio_devices.h>
#include "Resampler.h"

namespace mx
{
// Sound from an audio input of the computer (normally the synth's own USB audio), added to the plugin's output.
class UsbSound : private juce::AudioIODeviceCallback
{
public:
    ~UsbSound() override { close(); }
    static std::unique_ptr<juce::AudioIODeviceType> makeType()
    {
       #if JUCE_WINDOWS
        std::unique_ptr<juce::AudioIODeviceType> t(juce::AudioIODeviceType::createAudioIODeviceType_WASAPI(juce::WASAPIDeviceMode::shared));
       #elif JUCE_MAC
        std::unique_ptr<juce::AudioIODeviceType> t(juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
       #else
        std::unique_ptr<juce::AudioIODeviceType> t(juce::AudioIODeviceType::createAudioIODeviceType_ALSA());
       #endif
        if (t) t->scanForDevices(); return t;
    }
    static juce::StringArray inputs() { auto t = makeType(); return t ? t->getDeviceNames(true) : juce::StringArray(); }
    static bool isModx(const juce::String& n) { return n.containsIgnoreCase("modx"); }
    // wanted: empty = the MODX M's own USB audio. Message thread.
    bool open(const juce::String& wanted, double hostRate, int hostBlock)
    {
        close(); auto t = makeType(); if (!t) { error = "No audio system"; return false; }
        juce::String name; for (auto& n : t->getDeviceNames(true)) if (wanted.isEmpty() ? isModx(n) : n == wanted) { name = n; break; }
        if (name.isEmpty()) { error = "No USB sound found"; return false; }
        std::unique_ptr<juce::AudioIODevice> d(t->createDevice({}, name)); if (!d) { error = "Could not open the sound"; return false; }
        double rate = d->getCurrentSampleRate(); const auto rates = d->getAvailableSampleRates(); if (!rates.contains(rate)) rate = rates.contains(hostRate) ? hostRate : rates.isEmpty() ? 48000.0 : rates.getLast();
        juce::BigInteger in; in.setRange(0, juce::jmin(2, juce::jmax(1, d->getInputChannelNames().size())), true);
        const auto err = d->open(in, {}, rate, d->getDefaultBufferSize()); if (err.isNotEmpty() || !d->isOpen()) { error = err.isNotEmpty() ? err : "Could not open the sound"; return false; }
        { const juce::SpinLock::ScopedLockType l(lock); bridge.prepare(d->getCurrentSampleRate(), hostRate, d->getCurrentBufferSizeSamples(), hostBlock); }
        device = std::move(d); deviceName = name; error.clear(); active = true; openedAt = juce::Time::getMillisecondCounter(); firstFrames = 0; info = juce::String(device->getCurrentSampleRate(), 0) + " Hz, block " + juce::String(device->getCurrentBufferSizeSamples()) + ", " + juce::String(device->getCurrentBitDepth()) + " bit; DAW " + juce::String(hostRate, 0) + " Hz, block " + juce::String(hostBlock); device->start(this); return true;
    }
    void close() { active = false; if (device) { device->stop(); device->close(); device.reset(); } deviceName.clear(); }
    bool isOpen() const { return device != nullptr && active.load(); }
    bool lost() const { return failed.load(); }
    void addTo(juce::AudioBuffer<float>& b)   // audio thread
    {
        if (!active.load() || b.getNumChannels() < 1) return; const juce::SpinLock::ScopedTryLockType l(lock); if (!l.isLocked()) return;
        bridge.addTo(b.getWritePointer(0), b.getNumChannels() > 1 ? b.getWritePointer(1) : nullptr, b.getNumSamples());
    }
    float delayMs() const { return bridge.delay.load(); }
    // Plain numbers for finding sound trouble: what Windows promised, what really arrives, and how often it was late.
    juce::String report()
    {
        const auto now = juce::Time::getMillisecondCounter(); const double frames = (double) bridge.framesIn(); if (now - openedAt < 2000) return {}; if (firstFrames == 0) { firstFrames = frames; firstAt = now; return {}; }
        const double secs = (now - firstAt) / 1000.0; if (secs < 5) return {};
        return deviceName + "\n" + info + "\narrives at " + juce::String((frames - firstFrames) / secs, 1) + " Hz\ndelay " + juce::String(delayMs(), 1) + " ms\ngaps " + juce::String(bridge.underruns.load()) + "\n";
    }
    juce::String deviceName, error, info;
private:
    void audioDeviceIOCallbackWithContext(const float* const* in, int numIn, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        if (numIn > 0 && in[0] != nullptr) bridge.write(in[0], numIn > 1 && in[1] != nullptr ? in[1] : in[0], n);
        for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear(out[c], n);
    }
    void audioDeviceAboutToStart(juce::AudioIODevice*) override { failed = false; }
    void audioDeviceStopped() override {}
    void audioDeviceError(const juce::String&) override { failed = true; }
    juce::uint32 openedAt = 0, firstAt = 0; double firstFrames = 0; ClockBridge bridge; juce::SpinLock lock; std::unique_ptr<juce::AudioIODevice> device; std::atomic<bool> active { false }, failed { false };
};

// What was found at each of the synth's ports while nobody answered. Port 4 is the one for editors, so when it cannot be opened the others will not help.
struct PortStory
{
    enum { Silent = 1, Shut = 2 }; std::map<int, int> seen;   // port number -> what happened
    bool shut() const { const auto i = seen.find(4); return i != seen.end() ? i->second == Shut : !seen.empty() && std::all_of(seen.begin(), seen.end(), [](const auto& q) { return q.second == Shut; }); }
    bool silent(size_t ports) const { return !shut() && ports > 0 && seen.size() >= ports; }
    std::string note(size_t ports, bool chosen = false) const
    {
        if (shut() && chosen) return "The MIDI port chosen here is held by another program. Set MIDI port to Automatic, or close that program.";
        if (shut()) return "The synth's editor port is held by another program or by another MODX M Controller. Close that one: this window then connects by itself.";
        if (silent(ports)) return "The synth is on USB but does not answer. Switch the synth off and on, and look at MIDI Receive Bulk on it."; return {};
    }
    std::string list() const { std::string t; for (auto& q : seen) t += (t.empty() ? "port " : ", port ") + std::to_string(q.first) + (q.second == Shut ? " could not be opened (in use)" : " open, no answer"); return t.empty() ? "nothing tried yet" : t; }
};

// The synth's MIDI port, opened by the plugin. A small thread sends what is due every millisecond, so notes keep their place inside a block.
class SynthPort : private juce::MidiInputCallback, private juce::Thread
{
public:
    std::function<void(const juce::uint8*, int)> onReceive;   // MIDI thread
    std::function<void(juce::MidiBuffer&)> collect;            // sender thread: what the plugin wants to send now
    enum class State { Off, Missing, Busy, Connected };
    SynthPort() : juce::Thread("MODX M MIDI") {}
    ~SynthPort() override { close(); }
    // One of the synth's USB MIDI ports: 1 plays notes, 4 is the one Yamaha gives to editors. The number is part of the name ("MIDIOUT4 (MODX M)", "MODX M MIDI 4").
    struct Pair { juce::MidiDeviceInfo in, out; int number = 1; };
    static int numberOf(const juce::String& n)
    {
        for (auto* k : { "MIDIOUT", "MIDIIN" }) { const int i = n.indexOf(k); if (i >= 0) { const int v = n.substring(i + int(std::strlen(k))).getIntValue(); if (v > 0) return v; } }
        const auto t = n.trimEnd(); int k = t.length(); while (k > 0 && juce::CharacterFunctions::isDigit(t[k - 1])) --k; return k > 0 && k < t.length() && (t[k - 1] == ' ' || t[k - 1] == '-') ? t.substring(k).getIntValue() : 1;
    }
    static std::vector<Pair> pairs()
    {
        std::vector<Pair> v; const auto ins = juce::MidiInput::getAvailableDevices(); for (auto& o : juce::MidiOutput::getAvailableDevices()) { if (!UsbSound::isModx(o.name)) continue; for (auto& i : ins) if (UsbSound::isModx(i.name) && numberOf(i.name) == numberOf(o.name)) { v.push_back({ i, o, numberOf(o.name) }); break; } }
        const auto rank = [](int n) { return n == 4 ? 0 : n; }; std::stable_sort(v.begin(), v.end(), [&](const Pair& a, const Pair& b) { return rank(a.number) < rank(b.number); }); return v;
    }
    bool open(const Pair& p)   // message thread
    {
        close(); auto o = juce::MidiOutput::openDevice(p.out.identifier); auto i = o ? juce::MidiInput::openDevice(p.in.identifier, this) : nullptr; name = p.out.name; number = p.number;
        if (!o || !i) { state = State::Busy; return false; }
        { const juce::ScopedLock l(portLock); output = std::move(o); input = std::move(i); held.clear(); }
        state = State::Connected; input->start(); startThread(juce::Thread::Priority::high); return true;
    }
    void close()
    {
        const bool was = state.exchange(State::Off) == State::Connected; stopThread(2000);
        std::unique_ptr<juce::MidiInput> i; { const juce::ScopedLock l(portLock); if (was) releaseNotes(); testOut = nullptr; i = std::move(input); output.reset(); }
        if (i) i->stop();
    }
    // Tests only: everything that would go to the synth goes to this function; answers come in through receive().
    void openTest(std::function<void(const juce::MidiMessage&)> f, int n = 4) { close(); { const juce::ScopedLock l(portLock); testOut = std::move(f); } name = "MODX M"; number = n; state = State::Connected; startThread(); }
    void receive(const juce::MidiMessage& m) { handleIncomingMidiMessage(nullptr, m); }
    bool stillThere() const { if (testOut) return true; for (auto& d : juce::MidiOutput::getAvailableDevices()) if (d.name == name) return true; return false; }
    bool connected() const { return state.load() == State::Connected; }
    // Audio thread: a short message that must go out at this time (milliseconds, high resolution clock).
    void at(double due, const juce::uint8* d, int n)
    {
        if (n < 1 || n > 3) return; int a, na, b, nb; fifo.prepareToWrite(1, a, na, b, nb); if (na + nb < 1) return; auto& e = events[size_t(na ? a : b)]; e.due = due; e.n = juce::uint8(n); for (int i = 0; i < n; ++i) e.d[i] = d[i]; fifo.finishedWrite(1);
    }
    std::atomic<State> state { State::Off }; juce::String name; int number = 0;
private:
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m) override { if (onReceive) onReceive(m.getRawData(), m.getRawDataSize()); }
    void releaseNotes() { for (auto& k : held) if (k.second) put(juce::MidiMessage::noteOff(k.first >> 7, k.first & 127)); held.clear(); }
    void send(const juce::MidiMessage& m) { if (m.isNoteOnOrOff()) held[m.getChannel() << 7 | m.getNoteNumber()] = m.isNoteOn(); put(m); }
    void put(const juce::MidiMessage& m) { if (testOut) testOut(m); else if (output) output->sendMessageNow(m); }
    void run() override
    {
        juce::MidiBuffer out;
        while (!threadShouldExit())
        {
            { const juce::ScopedLock l(portLock);
              if (output || testOut)
              {
                  const double now = juce::Time::getMillisecondCounterHiRes();
                  while (fifo.getNumReady() > 0) { int a, na, b, nb; fifo.prepareToRead(1, a, na, b, nb); const auto e = events[size_t(na ? a : b)]; if (e.due > now + 0.5 && e.due < now + 500.0) break; fifo.finishedRead(1); send(juce::MidiMessage(e.d, e.n)); }
                  if (collect) { out.clear(); collect(out); for (const auto m : out) send(m.getMessage()); }
              } }
            wait(1);
        }
    }
    std::function<void(const juce::MidiMessage&)> testOut;
    struct Event { double due = 0; juce::uint8 d[3] {}, n = 0; };
    juce::CriticalSection portLock; std::unique_ptr<juce::MidiInput> input; std::unique_ptr<juce::MidiOutput> output; std::map<int, bool> held; juce::AbstractFifo fifo { 4096 }; std::array<Event, 4096> events;
};
}
