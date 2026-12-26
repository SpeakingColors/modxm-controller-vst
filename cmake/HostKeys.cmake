# Linux: the DAW keeps the computer keyboard while a plugin window is used.
# JUCE takes the keyboard on every click in a plugin window, and its window also swallows every key while the mouse is over it, so
# notes played on the computer keyboard and the space bar no longer reach the DAW (JUCE issues 1171 and 1760). This changes four places in the JUCE
# sources that were fetched for this build: a plugin window only takes the keys while a text field in it is being typed in, and
# hands them back afterwards. The standalone app is not touched.
# Use: include(cmake/HostKeys.cmake) and s87_host_keys(<JUCE folder>) after JUCE was made available.
function(s87_host_keys juce)
    set(peer "${juce}/modules/juce_gui_basics/native/juce_Windowing_linux.cpp")
    set(xwin "${juce}/modules/juce_gui_basics/native/juce_XWindowSystem_linux.cpp")
    set(comp "${juce}/modules/juce_gui_basics/components/juce_Component.cpp")
    macro(s87_swap file from to)
        file(READ "${file}" text)
        string(FIND "${text}" "s87 host keys" done)
        if(${ARGC} GREATER 3 OR done EQUAL -1)
            string(FIND "${text}" "${from}" at)
            if(at EQUAL -1)
                message(FATAL_ERROR "HostKeys.cmake does not know this JUCE version: ${file}")
            endif()
            string(REPLACE "${from}" "${to}" text "${text}")
            file(WRITE "${file}" "${text}")
        endif()
    endmacro()
    file(READ "${peer}" check)
    string(FIND "${check}" "s87 host keys" already)
    if(NOT already EQUAL -1)
        return()
    endif()

    s87_swap("${comp}" [==[    if (auto* peer = getPeer())
    {
        const WeakReference<Component> safePointer (this);
        peer->grabFocus();]==] [==[    if (auto* peer = getPeer())
    {
        const WeakReference<Component> safePointer (this);

       #if JUCE_LINUX || JUCE_BSD   // s87 host keys: only a text field takes the keyboard from the DAW
        if (s87IsPluginWindow (*peer))
        {
            auto* text = dynamic_cast<TextInputTarget*> (this);
            const auto typing = (text != nullptr && text->isTextInputActive()) || (bool) getProperties()["keepsKeys"];

            if (! typing)
            {
                if (currentlyFocusedComponent != nullptr && currentlyFocusedComponent->getPeer() == peer)
                    currentlyFocusedComponent->giveAwayKeyboardFocusInternal (true);
                else
                    s87TakeKeys (*peer, false);

                return;
            }

            s87TakeKeys (*peer, true);
        }
       #endif

        peer->grabFocus();]==] again)
    s87_swap("${comp}" [==[            Desktop::getInstance().triggerFocusCallback();
        }
    }
}

void Component::giveAwayKeyboardFocus()]==] [==[            Desktop::getInstance().triggerFocusCallback();

           #if JUCE_LINUX || JUCE_BSD   // s87 host keys
            if (s87Peer != nullptr && ComponentPeer::isValidPeer (s87Peer) && currentlyFocusedComponent == nullptr)
                s87TakeKeys (*s87Peer, false);
           #endif
        }
    }
}

void Component::giveAwayKeyboardFocus()]==] again)
    s87_swap("${comp}" [==[            if (auto* otherPeer = componentLosingFocus->getPeer())
                otherPeer->closeInputMethodContext();

            currentlyFocusedComponent = nullptr;]==] [==[            [[maybe_unused]] auto* s87Peer = componentLosingFocus->getPeer();

            if (auto* otherPeer = componentLosingFocus->getPeer())
                otherPeer->closeInputMethodContext();

            currentlyFocusedComponent = nullptr;]==] again)
    s87_swap("${comp}" [==[void Component::takeKeyboardFocus (]==] [==[#if JUCE_LINUX || JUCE_BSD   // s87 host keys, in juce_Windowing_linux.cpp
bool s87IsPluginWindow (ComponentPeer&);
void s87TakeKeys (ComponentPeer&, bool);
#endif

void Component::takeKeyboardFocus (]==] again)

    s87_swap("${xwin}" [==[    swa.event_mask = getAllEventsMask (styleFlags & ComponentPeer::windowIgnoresMouseClicks);]==]
                       [==[    swa.event_mask = getAllEventsMask (styleFlags & ComponentPeer::windowIgnoresMouseClicks);

    if (parentToAddTo != 0)     // s87 host keys: a plugin window leaves the keys to the DAW until a text field needs them
        swa.event_mask &= ~(KeyPressMask | KeyReleaseMask);]==] again)

    s87_swap("${peer}" [==[            setVisible (true);
            grabFocus();]==] [==[            setVisible (true);

            if (! (parentWindow != 0 ? ! s87Keys : (styleFlags & windowIgnoresKeyPresses) != 0))     // s87 host keys
                grabFocus();]==] again)
    s87_swap("${peer}" [==[    ::Window getParentWindow()                         { return parentWindow; }]==] [==[    // s87 host keys: true while a text field of this plugin window is typed in
    bool s87Keys = false;
    ::Window s87Before = 0;

    void s87TakeKeysNow (bool take)
    {
        if (parentWindow == 0 || take == s87Keys)
            return;

        s87Keys = take;
        auto* x = X11Symbols::getInstance();
        auto* display = XWindowSystem::getInstance()->getDisplay();
        XWindowSystemUtilities::ScopedXLock xLock;

        XWindowAttributes atts;
        const long keys = KeyPressMask | KeyReleaseMask;

        if (x->xGetWindowAttributes (display, windowH, &atts) == 0)
            return;

        x->xSelectInput (display, windowH, take ? (atts.your_event_mask | keys) : (atts.your_event_mask & ~keys));

        int revert = 0;
        ::Window now = 0;
        x->xGetInputFocus (display, &now, &revert);

        if (take)
        {
            s87Before = now;
            return;     // JUCE sets the focus itself next
        }

        if (now != windowH)
            return;     // somebody else has it already

        // back to the window that had it, when that is still one around this one; otherwise to the window this one sits in
        auto goal = parentWindow;

        for (auto w = parentWindow; w != 0;)
        {
            ::Window root = 0, parent = 0, *children = nullptr;
            unsigned int n = 0;

            if (w == s87Before)
            {
                goal = w;
                break;
            }

            if (x->xQueryTree (display, w, &root, &parent, &children, &n) == 0)
                break;

            if (children != nullptr)
                x->xFree (children);

            if (parent == root)
                break;

            w = parent;
        }

        x->xSetInputFocus (display, goal, RevertToParent, CurrentTime);
        x->xFlush (display);
    }

    ::Window getParentWindow()                         { return parentWindow; }]==] again)
    s87_swap("${peer}" [==[bool Desktop::canUseSemiTransparentWindows() noexcept]==] [==[bool s87IsPluginWindow (ComponentPeer& p)
{
    auto* peer = dynamic_cast<LinuxComponentPeer*> (&p);
    return peer != nullptr && peer->getParentWindow() != 0;
}

void s87TakeKeys (ComponentPeer& p, bool take)
{
    if (auto* peer = dynamic_cast<LinuxComponentPeer*> (&p))
        peer->s87TakeKeysNow (take);
}

bool Desktop::canUseSemiTransparentWindows() noexcept]==] again)
    message(STATUS "The DAW keeps the computer keyboard (JUCE changed for this build)")
endfunction()
