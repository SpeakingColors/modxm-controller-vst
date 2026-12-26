// Linux: the DAW keeps the computer keyboard while the plugin window is used. See KeysDaw.h. Run with xvfb-run.
#include "../src/Plugin.cpp"
#include "KeysDaw.h"
namespace mx { struct Peek { static juce::Point<int> search(App& a, float s) { for (auto& h : a.hot) if (h.tip == "Type to search") return { int((h.area.cx() + App::Cheek) * s), int((h.area.y + 14) * s) }; return {}; } static juce::String text(App& a) { return a.editing ? a.typed : a.find; } }; }
int main()
{
    XSetErrorHandler([] (Display*, XErrorEvent*) { return 0; });      // a server without a window manager misses some names JUCE uses
    juce::ScopedJuceInitialiser_GUI gui; Daw daw;
    Processor p; p.testing = true; std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor()); auto* e = dynamic_cast<Editor*>(ed.get()); const float s = float(ed->getWidth()) / float(Editor::W);
    e->window().v.nav = 6; { juce::Image i(juce::Image::RGB, ed->getWidth(), ed->getHeight(), true); juce::Graphics g(i); ed->paintEntireComponent(g, true); }   // the library
    const auto at = [s] (float x, float y) { return juce::Point<int>(int((x + mx::App::Cheek) * s), int(y * s)); }; const auto field = mx::Peek::search(e->window(), s); check(field.x > 0, "the library has a search field");
    return keysTest(daw, ed, { at(-30, 400) }, field, [e] { return mx::Peek::text(e->window()); });
}
