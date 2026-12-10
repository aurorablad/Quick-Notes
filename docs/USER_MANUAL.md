# Quick Notes - user manual

## Basics
- **Note window.** A sticky note. Several notes can live in one window as **tabs**. A tab bar appears when
  a window holds two or more notes. Starting the program again while it runs brings every note back.
- **Title bar buttons:** `=` menu, note symbol (voice note on/off), `+` new tab, `_` minimise, box maximise, `x` hide.
  Double-click the title bar to **roll up** the window to just its title bar.
- **Everything saves itself** about half a second after you stop typing, and when a window closes.
- **Tray icon:** click to hide or show all notes; right-click for the menu (new window, show/hide all, record
  a voice note, recordings, all notes and settings, about, quit). "x" and Esc only **hide** a window; use
  Quit to stop the program.

## Keys
| Key | Does |
|---|---|
| Ctrl+N | New note window |
| Ctrl+T | New tab (note) in this window |
| Ctrl+W | Move the current note to the Trash (asks first) |
| Ctrl+S | Save now |
| Ctrl+F | Open All notes (search, Trash, settings) |
| Ctrl+Z / Ctrl+Y (Ctrl+Shift+Z) | Undo / redo |
| F2 | Rename the note |
| Alt+T or Ctrl+Shift+V | Turn the note into a voice note, or back |
| Ctrl+R | Record (in a voice note: start/stop; in a text note: open the recorder) |
| Space | In a voice note: play / pause |
| Esc | Hide the window |
| Ctrl+Q | Quit |
Ctrl+click on a web address in a note opens it in your browser (the only thing here that involves the web;
the program itself never connects to anything).

## The note menu (`=`)
New window, New tab, Rename note, Rename window, Move note to (another window), Delete note (to Trash),
Remind me, Turn into voice note / text note, Voice notes, Undo, Redo, Colour, Background image,
Waveform style, Font, Transparency, Retro scanlines, Retro flicker, Always on top, Sticky (all workspaces),
Roll up, All notes, Hide this window, Quit. Settings such as colour belong to the **window**, not to a single tab.

## All notes (Ctrl+F or tray menu)
Search titles and text, show the **Trash** (Restore, or Delete = forever), Open, New window, Show all,
Recordings, Import Xfce notes (a copy; the originals are not changed), Backup and export,
Start at login, Hide notes from taskbar, and the format for new voice recordings.

## Colours, backgrounds, effects
- **Colour:** classic yellow, pink, purple, Retro Term Green / Amber / Blue / Purple. *Custom paper colour*
  opens a chooser; text colour is chosen automatically (dark or light) or set with *Custom text colour*;
  *Reset custom colours* goes back to the theme.
- **Background image:** pick a picture (up to 25 MB). A copy is kept by the program, so moving the original
  does no harm. *Paper colour over picture* (0-90 %) fades the picture so text stays readable.
- **Retro scanlines / Retro flicker:** two separate check boxes. They are drawn by the program and need no compositor.
  Flicker uses a little CPU while the window is visible.

## Voice notes
- **Alt+T** (or the note-symbol button, or Ctrl+Shift+V) turns the current note into a voice note: a waveform,
  Rec / Pause / Stop, Play and a seek bar. Press it again to get the text note back. The text you typed is
  kept while it is a voice note, and nothing is ever deleted by switching. Stop a recording before switching.
- **Record:** Ctrl+R or the Rec button. Pause and resume are available. Stop saves the recording and attaches
  it to the note. A new recording becomes the one that plays; older ones stay in the Recordings window.
- **Play:** Space or the Play button; drag the seek bar. The waveform moves with the sound.
- **Waveform style** (note menu): Bars, Squiggle line, Level outline, Dots, Equaliser blocks. The colours come
  from the window's colour. The waveform shows loudness over time, not the exact sound curve.
- A text note can also have recordings attached: note menu > Voice notes > Record, Play, Detach, Attach.
- **Recordings window** (tray menu): list, Play, Rename, Delete (asks first; removes the audio file for good), New recording.
- If there is no microphone or the sound service is down you get a plain message, not a crash.
  Closing the recorder while recording saves what was recorded. After a crash or power cut, an unfinished
  recording is added to the list at the next start.

## Reminders
Note menu > **Remind me...** (text or voice note): pick a date and time or a quick button (in 1 hour, tomorrow
9:00, in 3 days 17:00). At that time the note's window is shown, raised and kept on top for a few seconds.
The program must be running (use *Start at login*). A reminder missed while it was closed fires at the next
start. Each reminder fires once. A voice note does not start playing by itself.

## Backup, export, import
See [BACKUP.md](BACKUP.md).

## Where things are stored
See [DATABASE.md](DATABASE.md).
