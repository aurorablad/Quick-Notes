# lcos-probe

A throwaway test app that checks what LCOS Notes needs. It is not LCOS Notes.

## Run it

    sh build-and-run.sh

## Test steps

1. Open the classic note. Type, move, resize, tick "Always on top", and click another window over it.
2. Open the borderless note. Move and resize it with its two drag areas.
3. Close the probe, run `./build/lcos-probe`, and open both notes. Are text, position and size back?
4. Click "Force-kill app", then start it again. Look for "OK data survived forced kill".
5. Record Ogg: speak, Pause, wait, Resume, speak, Stop. Play Ogg. Repeat for WAV.
6. Unplug or disable the microphone and try to record. Note the message.
7. Record Ogg, speak, then close the probe without pressing Stop. Reopen and click "Play unfinished Ogg".

## Send back

- `~/lcos-probe-report.txt`
- `~/lcos-probe-build.txt`
- A line for anything that looked or sounded wrong.

The app uses no network (the script's package install does). It records only when you press a Record button.
Test recordings are in `~/.local/share/lcos-probe/`; delete that folder when finished.
