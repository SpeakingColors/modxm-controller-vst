// Linux only: does the DAW keep the computer keyboard while the plugin window is used? A plain X11 window plays the DAW, the plugin's
// window sits in it the way a DAW puts it there. The mouse and the keys are real ones from the X server (XTEST). Needs xvfb-run.
// Include it after the plugin's own headers.
#pragma once
#define Font XFont
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#undef Font
#undef None
#undef Bool
#undef Status
#undef KeyPress
static int failed = 0; static void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++failed; }

struct Daw
{
    Display* d = XOpenDisplay(nullptr); Window w = 0; int keys = 0;
    Daw() { w = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1500, 1200, 0, 0, 0); XSelectInput(d, w, KeyPressMask | KeyReleaseMask | FocusChangeMask); XMapRaised(d, w); XSync(d, False); spin(200); XSetInputFocus(d, w, RevertToParent, CurrentTime); XSync(d, False); }
    void spin(int ms) { const auto end = juce::Time::getMillisecondCounter() + juce::uint32(ms); while (juce::Time::getMillisecondCounter() < end) { juce::MessageManager::getInstance()->runDispatchLoopUntil(10); XEvent e; while (XPending(d)) { XNextEvent(d, &e); if (e.type == 2) ++keys; } } }
    void click(int x, int y) { XTestFakeMotionEvent(d, -1, x, y, CurrentTime); XTestFakeButtonEvent(d, 1, True, CurrentTime); XSync(d, False); spin(80); XTestFakeButtonEvent(d, 1, False, CurrentTime); XSync(d, False); spin(150); }
    int type(KeySym k) { const int was = keys; const auto c = XKeysymToKeycode(d, k); XTestFakeKeyEvent(d, c, True, CurrentTime); XTestFakeKeyEvent(d, c, False, CurrentTime); XSync(d, False); spin(150); return keys - was; }
};


inline juce::TextEditor* firstField(juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* t = dynamic_cast<juce::TextEditor*>(k)) if (t->isShowing()) return t; if (auto* t = firstField(*k)) return t; } return nullptr; }
// field: where a text field is, in the window ({} = the first TextEditor that shows); text: what is written in it now
inline int keysTest(Daw& daw, std::unique_ptr<juce::AudioProcessorEditor>& ed, std::vector<juce::Point<int>> spots, juce::Point<int> at = {}, std::function<juce::String()> text = {})
{
    ed->setVisible(true); ed->addToDesktop(0, (void*) daw.w); ed->setTopLeftPosition(0, 0); daw.spin(600);
    const int w = ed->getWidth(), h = ed->getHeight(); std::printf("window %d x %d\n", w, h); if (spots.empty()) spots = { { w / 4, h / 4 } };
    check(daw.type(XK_a) == 1, "before anything: the DAW gets the key");
    for (auto p : spots) { daw.click(p.x, p.y); check(daw.type(XK_a) == 1 && daw.type(XK_space) == 1, ("after a click at " + p.toString() + ": the DAW gets the key and the space bar").toRawUTF8()); }
    auto* f = text ? nullptr : firstField(*ed); if (f != nullptr) { at = ed->getLocalPoint(f, f->getLocalBounds().getCentre()); text = [f] { return f->getText(); }; }
    if (text)
    {
        const auto was = text(); daw.click(at.x, at.y); const int stolen = daw.type(XK_b) + daw.type(XK_c); std::printf("      field: \"%s\", the DAW got %d\n", text().toRawUTF8(), stolen);
        check(text().contains("bc") && stolen == 0, "typing in a text field goes to the field"); daw.type(XK_Return); const auto now = text(); check(daw.type(XK_a) == 1 && text() == now, "after Enter the DAW gets the keys again");
    }
    else std::printf("      no text field on this page\n");
    ed = nullptr; daw.spin(100); check(daw.type(XK_a) == 1, "window closed: the DAW gets the key");
    std::printf(failed ? "%d FAILED\n" : "all right\n", failed); return failed ? 1 : 0;
}
