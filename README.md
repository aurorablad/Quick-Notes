# Quick Notes 0.0.1

<img width="880" height="760" alt="quick-notes" src="https://github.com/user-attachments/assets/31b33dae-55fa-46ac-b4a6-615b00fdcb65" />

Sticky notes and voice notes for the Linux desktop. Made for LCOS (Devuan, Xfce, X11) to replace
Xfce Notes, and it runs on other GTK 3 desktops (tested on MX Linux).

- **Offline only.** No accounts, no telemetry, no AI, no network access, no systemd, no Electron.
- C++17, GTK 3 (gtkmm), SQLite, GStreamer. Licence: GPL-3.0-or-later.

## About this project

I'm a novice Python programmer, **not** a C++ programmer, and C++ is what this app is written in.
It was built with a lot of AI assistance (Anthropic's Claude), which wrote the code while I decided what
it should do, tested every build on my own computers (LCOS and MX Linux) and reported what worked and
what didn't. I wanted sticky notes with a **voice note** option, and nothing I found did that, so this exists.
I'll keep trying to make it better. Bug reports and suggestions are welcome (open an Issue); please be patient,
I'm still learning.

Because of that, treat it as a hobby project: it is tested, but not by a professional team. Back up your notes
(there is a Backup button) and read docs/KNOWN_LIMITATIONS.md.

## Get it

- **Just use it:** download the AppImage and its `.sha256` file from the
  [Releases page](../../releases), then follow "Run" below.
- **Build it yourself / install natively:** see [docs/BUILDING.md](docs/BUILDING.md). If your system is older than
  glibc 2.38 (for example Debian 12) the AppImage will not start, but building from source works.

## Run

    sha256sum -c Quick-Notes-0.0.1-x86_64.AppImage.sha256
    chmod +x Quick-Notes-0.0.1-x86_64.AppImage
    ./Quick-Notes-0.0.1-x86_64.AppImage

Put the AppImage where it will stay before ticking "Start at login". To stop it from a terminal:
`pkill -9 -i -f quick-notes`.

Requirements: 64-bit Linux with glibc 2.38 or newer, GTK 3.24, GStreamer 1.24 or newer
(base and good plugins, plus Vorbis) and PulseAudio (or PipeWire's pulse service) for sound.
See [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).

## What it does

- Note windows with several notes as tabs; rename, move notes between windows
- Autosave, undo/redo, search, Trash with restore, one-time import of Xfce Notes
- Colours: classic yellow, pink, purple, retro terminal green, amber, blue and purple; custom colours;
  image backgrounds; optional retro scanlines and flicker
- Font, transparency, always on top, sticky on all workspaces, roll up
- **Voice notes:** turn any note into a voice note (Alt+T), record with pause, play back with a moving
  waveform in five styles, Ogg Vorbis or WAV
- **Reminders:** pop a text or voice note up at a chosen date and time
- **Backup and restore** (one archive file), **export and import** as plain text files
- Tray icon, hide from taskbar, start at login

## Documentation

| | |
|---|---|
| [docs/USER_MANUAL.md](docs/USER_MANUAL.md) | How to use everything |
| [docs/BACKUP.md](docs/BACKUP.md) | Backup, restore, export, import |
| [docs/AUDIO.md](docs/AUDIO.md) | Recording, playback, formats |
| [docs/DATABASE.md](docs/DATABASE.md) | Where data lives and how it is stored |
| [docs/PRIVACY.md](docs/PRIVACY.md) | What the program does and does not do |
| [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md) | Tested systems and requirements |
| [docs/TESTING.md](docs/TESTING.md) | What was tested, how, and what was not |
| [docs/KNOWN_LIMITATIONS.md](docs/KNOWN_LIMITATIONS.md) | Honest list of gaps |
| [docs/BUILDING.md](docs/BUILDING.md) | Build from source, make the AppImage |
| [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md) | Libraries used and their licences |
| [CHANGELOG.md](CHANGELOG.md), [RELEASE_NOTES.md](RELEASE_NOTES.md) | History |

Early test builds were numbered 0.1.0 to 0.4.1 under the name LCOS Notes. Release numbering starts again
at 0.0.1 with the final name, Quick Notes. Your existing data is picked up automatically.
