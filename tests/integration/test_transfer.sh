#!/bin/sh
# Integration test for backup / restore / export / import and WAV recording.
# Usage: test_transfer.sh PATH-TO-quick-notes     (needs tar; uses a private HOME; no display needed)
BIN="$1"; set -u
fail() { echo "FAIL: $*"; exit 1; }
T=$(mktemp -d); export HOME="$T/home" XDG_DATA_HOME="$T/home/data" XDG_CONFIG_HOME="$T/home/cfg"
export LCOS_NOTES_AUDIO_TEST=1
mkdir -p "$T/in" "$T/home" "$T/out"
printf 'First note \xc3\xa9\nline two\n' > "$T/in/First.txt"
printf 'Second note\n' > "$T/in/Second note.md"
printf 'short\n' > "$T/in/B.md"
printf '\377\376 not utf8' > "$T/in/Broken.txt"
echo ignored > "$T/in/readme.pdf"

out=$("$BIN" --import "$T/in") || fail "import: $out"
echo "$out" | grep -q 'Imported 3 note(s), skipped 1' || fail "import counts: $out"

# a recording file to make sure archives carry audio and pictures too
mkdir -p "$XDG_DATA_HOME/lcos-notes/recordings" "$XDG_DATA_HOME/lcos-notes/backgrounds"
echo AUDIO > "$XDG_DATA_HOME/lcos-notes/recordings/rec-test.ogg"
echo PICTURE > "$XDG_DATA_HOME/lcos-notes/backgrounds/bg-test.png"

"$BIN" --backup "$T/out/b.tar.gz" || fail "backup"
tar -tzf "$T/out/b.tar.gz" | grep -q '^notes.db$' || fail "archive has no database"
tar -tzf "$T/out/b.tar.gz" | grep -q 'recordings/rec-test.ogg' || fail "archive has no recording"

"$BIN" --export "$T/out/export" > "$T/exp.txt" || fail "export"
grep -q 'Exported 3 note' "$T/exp.txt" || fail "export count: $(cat "$T/exp.txt")"
f=$(find "$T/out/export" -name 'First.txt'); [ -n "$f" ] || fail "exported file missing"
grep -q 'line two' "$f" || fail "exported text wrong"

# destroy the live data, then restore from the archive
rm -rf "$XDG_DATA_HOME/lcos-notes/notes.db"* "$XDG_DATA_HOME/lcos-notes/recordings" "$XDG_DATA_HOME/lcos-notes/backgrounds"
"$BIN" --restore "$T/out/b.tar.gz" > "$T/res.txt" || fail "restore: $(cat "$T/res.txt")"
grep -q 'Backup restored' "$T/res.txt" || fail "restore message: $(cat "$T/res.txt")"
[ -f "$XDG_DATA_HOME/lcos-notes/recordings/rec-test.ogg" ] || fail "recording not restored"
[ -f "$XDG_DATA_HOME/lcos-notes/backgrounds/bg-test.png" ] || fail "picture not restored"
"$BIN" --export "$T/out/export2" > "$T/exp2.txt" || fail "export after restore"
grep -q 'Exported 3 note' "$T/exp2.txt" || fail "notes missing after restore: $(cat "$T/exp2.txt")"

# the previous data is kept and bad archives are refused without changing anything
ls "$XDG_DATA_HOME/lcos-notes" | grep -q '^before-restore-' || fail "no before-restore folder"
echo "not an archive" > "$T/out/bad.tar.gz"
if "$BIN" --restore "$T/out/bad.tar.gz" >/dev/null 2>&1; then fail "bad archive accepted"; fi
mkdir -p "$T/evil/x"; echo hi > "$T/evil/x/f"
tar -czf "$T/out/evil.tar.gz" -C "$T/evil" x
if "$BIN" --restore "$T/out/evil.tar.gz" >/dev/null 2>&1; then fail "foreign archive accepted"; fi
tar -czf "$T/out/dots.tar.gz" -C "$T/in" --transform 's,^,../,' First.txt 2>/dev/null
if "$BIN" --restore "$T/out/dots.tar.gz" >/dev/null 2>&1; then fail "path-escaping archive accepted"; fi
"$BIN" --export "$T/out/export3" | grep -q 'Exported 3 note' || fail "data changed by a refused restore"

# audio engine, both formats
"$BIN" --selftest-audio ogg | grep -q 'OK playback' || fail "ogg selftest"
"$BIN" --selftest-audio wav | grep -q 'OK playback' || fail "wav selftest"
rm -rf "$T"
echo "PASS"
