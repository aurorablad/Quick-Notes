#!/bin/sh
# Release checks. Usage: sh scripts/release-check.sh [AppImage-file]   (from anywhere)
cd "$(dirname "$0")/.." || exit 2
fail=0
ok() { echo "PASS  $*"; }
bad() { echo "FAIL  $*"; fail=1; }
ver=$(sed -n 's/^project(quick-notes VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "$ver" ] && ok "version $ver found in CMakeLists.txt" || bad "no version in CMakeLists.txt"

grep -q "^## $ver" CHANGELOG.md && ok "CHANGELOG has a $ver section" || bad "CHANGELOG has no section for $ver"
grep -q "^# Quick Notes $ver" README.md && ok "README title is Quick Notes $ver" || bad "README title does not match $ver"
grep -q "^# Quick Notes $ver" RELEASE_NOTES.md && ok "RELEASE_NOTES title matches" || bad "RELEASE_NOTES title does not match $ver"
[ -f LICENSE ] && grep -q 'GNU GENERAL PUBLIC LICENSE' LICENSE && ok "LICENSE present (GPL)" || bad "LICENSE missing"

old=$(grep -rn 'LCOS Notes' src packaging docs/USER_MANUAL.md 2>/dev/null)
[ -z "$old" ] && ok "no old product name in code, packaging or manual" || { bad "old name 'LCOS Notes' still used:"; echo "$old"; }

missing=$(for f in $(find src tests -name '*.cpp' -o -name '*.h' | sort); do grep -q 'SPDX-License-Identifier' "$f" || echo "$f"; done)
[ -z "$missing" ] && ok "every source file has an SPDX licence line" || { bad "no SPDX line in:"; echo "$missing"; }

for doc in README.md docs/USER_MANUAL.md docs/BACKUP.md docs/AUDIO.md docs/DATABASE.md docs/PRIVACY.md docs/COMPATIBILITY.md \
           docs/TESTING.md docs/KNOWN_LIMITATIONS.md docs/BUILDING.md docs/THIRD_PARTY.md; do
  [ -s "$doc" ] || bad "missing or empty $doc"
done
for link in $(grep -o '(docs/[A-Z_]*\.md)' README.md | tr -d '()'); do [ -f "$link" ] || bad "README links to missing $link"; done
ok "documentation files present and README links resolve"

bad_words=$(grep -rniE 'systemd|electron|telemetry|analytics|openai|anthropic|api[_-]?key' src 2>/dev/null)
[ -z "$bad_words" ] && ok "no forbidden technologies mentioned in source" || { bad "forbidden words in source:"; echo "$bad_words"; }

b=$(mktemp -d)
if cmake -S . -B "$b" -DCMAKE_BUILD_TYPE=Release >/dev/null 2>&1 && cmake --build "$b" -j4 2>&1 | grep -qE 'error|warning:'; then
  bad "build has errors or warnings"
else
  ok "clean build, no warnings"
fi
if (cd "$b" && ctest --output-on-failure >/dev/null 2>&1); then ok "ctest (unit, backup/restore/export/import, audio self-test)"; else bad "ctest failed"; fi
net=$(ldd "$b/quick-notes" 2>/dev/null | grep -iE 'curl|soup|libnm|ssl|gnutls|avahi|libproxy')
[ -z "$net" ] && ok "binary links no network libraries" || { bad "network-related libraries linked:"; echo "$net"; }
rm -rf "$b"

if [ -n "$1" ]; then
  img=$(readlink -f "$1")
  (cd "$(dirname "$img")" && sha256sum -c "$(basename "$img").sha256" >/dev/null 2>&1) && ok "AppImage checksum matches" || bad "AppImage checksum mismatch"
  out=$("$img" --appimage-extract-and-run --version 2>&1 || "$img" --version 2>&1)
  echo "$out" | grep -q "quick-notes $ver" && ok "AppImage reports version $ver" || bad "AppImage version output: $out"
  LCOS_NOTES_AUDIO_TEST=1 "$img" --selftest-audio ogg 2>&1 | grep -q 'OK playback' && ok "AppImage audio self-test (ogg)" || bad "AppImage audio self-test failed"
  LCOS_NOTES_AUDIO_TEST=1 "$img" --selftest-audio wav 2>&1 | grep -q 'OK playback' && ok "AppImage audio self-test (wav)" || bad "AppImage WAV self-test failed"
fi
[ $fail = 0 ] && echo "ALL CHECKS PASSED" || echo "SOME CHECKS FAILED"
exit $fail
