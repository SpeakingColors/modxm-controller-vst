**The whole window is new, and it now controls the whole synth.** The layout follows the workflow MODX M owners know, so you are not lost in it.

**New in 0.3.9**
- Linux: the DAW keeps the computer keyboard while you use the window. You can play notes and press the space bar right after turning a knob. Only a text field takes the keys while you type in it. Tested in a stand-in window, not yet in every DAW.

**New in 0.3.8**
- Linux: one data folder for every DAW. ~/.local/share/Studio 87/MODX M Controller, also a DAW installed as a Flatpak (Bitwig, Reaper and Ardour from Flathub). What an older version kept elsewhere (~/.config/Studio 87, or a Flatpak DAW's own folder under ~/.var/app) is copied there once, the newer file wins, and the old folder stays with a note in it.
- A MIDI port chosen by hand that cannot be opened is no longer called "the editor port".

**New in 0.3.7**
- When the synth does not connect, the window now says why instead of "Asking the synth..." for ever: another program holds the editor port, or the ports are free and the synth is silent. "Check the synth" writes down what it found at each port.
- The MIDI port and the USB sound input you choose are remembered for every new instance. Projects keep their own.

**Fixed in 0.3.6**
- Reading a User bank or "Back up everything" while the preset types were being read ended with "The synth does not send its stored sounds". Questions to the synth now wait their turn.
- Choosing a sound during that reading could put pieces of another preset into the sound on the screen. That cannot happen any more.
- Two synthesis filters at once (for example AWM2 and AN-X) show sounds with either one. Before, only sounds with both.
- read-log.txt in the plugin's data folder says how long the synth took for every sound. It stays on your computer.

**New in 0.3.5**
- Clicking a synthesis filter starts the reading of the preset types by itself, and an empty list always says why it is empty.

**New in 0.3.4: see and filter the synthesis**
- Every sound in the list shows what it is made of: AWM2 (samples), AN-X (analog), FM-X or drums. Filter by it, and by one part or several.
- Yamaha prints no list of this, so press "Read the type of every preset from the synth" once. It runs in the background, can be stopped, goes on where it was, and is remembered. Nothing on the synth is changed.
- New option "Double click resets a control": turns double click (type a value) and Ctrl click (back to the default) round, for every project.

**New in 0.3.3: reads a real MODX M**
- Whole sounds, banks and storing: the length number in Yamaha's dumps also counts the address, which their list does not say. Older versions took every answer of a real synth for damaged ("The synth did not send the sound").
- "Check the synth" now also writes down the raw answers, and tries smaller questions when the whole sound does not come.
- An old project that was saved without its parts no longer goes to the synth: the sound of the synth is read instead.
- Window size: click the % at the top right for a menu. "Make this my default size" is used by every new window and every reset.
- The new cat head, in the window and as the icon.

**New in 0.3.2: user curves and tunings**
- Draw the synth's 32 user curves by hand (gear, "User curves"), with ready shapes, names, copy, and a file to save them in. The eight user tunings have names too.
- Control Assign and Motion Sequencer show your own curves by name and shape. The preset curves Harmonic and Steps now have their names.
- Smart Morph shows the picture of a map that was learned on the synth. A map that comes in several messages is kept whole.
- A name that was not read from the synth before is now replaced completely.

**New in 0.3.1: safer with a real synth**
- "Check the synth" (click the status at the top): reads everything, compares, changes nothing, writes a report.
- Before it stores, it saves a copy of the old sound. Afterwards every block is compared, also for whole banks.
- Lost, damaged or late answers are noticed and asked again, and can no longer end up as your sound or in the wrong place of a bank.
- Fixed a crash when renaming a knob with a double click.

- **Instrument plugin** (VST3 and CLAP) plus a standalone app. It opens the synth's USB MIDI and USB sound by itself, so it also works in DAWs that block SysEx, such as Ableton Live
- **Everything can be edited**: all 1661 parameters of AWM2, Drum, FM-X and AN-X parts, 104 effect types, EQs, envelopes, Motion Sequencer, arpeggios, control assign, scenes, Super Knob, Knob Auto, Live Set, system settings
- **Both ways**: what you turn on the synth moves in the window, and the other way round
- **Sounds**: browse and search all presets and user banks, load a single part, favourites, read and back up banks, store with a read-back check, files, undo and compare
- **Automation**: 588 fixed lanes, and 128 free ones for any other control (right click, "Automate this in the DAW"). "Learn" links a knob of any MIDI controller
- **Total recall**: the sound is saved in the DAW project and sent to the synth when you open it
- **More than the original**: algorithm browser with a chain and carrier filter, long tempo-synced envelopes and risers of 1 to 16 bars, blending four sounds with a dot, MPE by spreading a part over several parts, spectrum and loudness page

**Honest status:** tested against a simulated MODX M built from Yamaha's own Data List, in pluginval and in a real window. **On a real MODX M6 (firmware 3.00) so far: presets, notes, USB sound, single values and reading a whole sound with its parts and loading a preset into a part work. Storing and reading the preset types are not confirmed there yet.** Back up your user banks first (Transfer, "Back up everything").

On the synth: Utility > Settings > Advanced > MIDI Receive Bulk: On. Close Yamaha's own plugin and MODX Connect while you use this one. One zip with installers, manual and INSTALL.txt. Free and open source, not made or endorsed by Yamaha.
