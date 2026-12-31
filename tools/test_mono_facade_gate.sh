#!/usr/bin/env bash
# tiramisu/tools/test_mono_facade_gate.sh — prove the packaging gate actually
# catches the v0.2.71.0 Celeste regression, offline.
#
# The regression: `cp -r` (not -L) of /usr/lib/mono/4.5 keeps Debian's
# symlink farm, and makemsix drops symlinks, so the MSIX had no System.dll.
# Nothing failed until a console ran Celeste.
#
# This test builds three synthetic layouts and asserts the shared checker's
# verdict on each:
#   1. symlinked facades   -> FAIL (this is v0.2.71.0's shape)
#   2. cp -rL dereferenced  -> PASS
#   3. truncated real file  -> FAIL
# plus a static check that build-host.sh and pack.sh both call the checker,
# so a future edit cannot quietly drop the gate.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
checker="$here/tools/check_mono_layout.sh"
tmp="$(mktemp -d /tmp/mono-gate.XXXXXX)"
trap 'rm -rf "$tmp"' EXIT

pass=0
fail=0
ok() { echo "PASS $1"; pass=$((pass + 1)); }
no() { echo "FAIL $1"; fail=$((fail + 1)); }

# --- fixture: a fake framework where the facades are symlinks into gac ------
mk_src() {
  local d="$1"
  mkdir -p "$d/gac" "$d/4.5"
  for asm in mscorlib System System.Core System.Xml; do
    # > 64 KB so the size rule is not what decides the verdict
    python3 - "$d/gac/$asm.dll" <<'PY'
import sys
open(sys.argv[1], "wb").write(b"\x7fMono" + b"\0" * 70000)
PY
    ln -s "../gac/$asm.dll" "$d/4.5/$asm.dll"
  done
}

# --- 1. the regression shape must be rejected -------------------------------
src="$tmp/src"
mk_src "$src"
if bash "$checker" "$src" >/dev/null 2>&1; then
  no "symlinked 4.5 layout is rejected (v0.2.71.0 shape)"
else
  ok "symlinked 4.5 layout is rejected (v0.2.71.0 shape)"
fi

# --- 2. cp -rL must produce a passing layout -------------------------------
lay="$tmp/layout"
mkdir -p "$lay"
cp -rL "$src/4.5" "$lay/"
if bash "$checker" "$lay" >/dev/null 2>&1; then
  ok "cp -rL layout passes"
else
  no "cp -rL layout passes"
fi

# --- 3. a truncated real file must be rejected -----------------------------
trunc="$tmp/trunc"
mkdir -p "$trunc/4.5"
for asm in mscorlib System System.Core System.Xml; do
  python3 - "$trunc/4.5/$asm.dll" <<'PY'
import sys
open(sys.argv[1], "wb").write(b"\x7fMono" + b"\0" * 1000)
PY
done
if bash "$checker" "$trunc" >/dev/null 2>&1; then
  no "truncated assembly is rejected"
else
  ok "truncated assembly is rejected"
fi

# --- 4. a missing 4.5 tree must be rejected --------------------------------
if bash "$checker" "$tmp/nowhere" >/dev/null 2>&1; then
  no "missing 4.5 tree is rejected"
else
  ok "missing 4.5 tree is rejected"
fi

# --- 5. the real host framework, dereferenced, must pass --------------------
if [[ -d /usr/lib/mono/4.5 ]]; then
  h="$tmp/host"
  mkdir -p "$h"
  cp -rL /usr/lib/mono/4.5 "$h/"
  if bash "$checker" "$h" >/dev/null 2>&1; then
    ok "host framework /usr/lib/mono/4.5 passes after -L"
  else
    no "host framework /usr/lib/mono/4.5 passes after -L"
  fi
else
  echo "SKIP host framework check (/usr/lib/mono/4.5 absent)"
fi

# --- 6. both packaging paths must call the shared checker ------------------
if grep -q 'check_mono_layout.sh' "$here/tools/build-host.sh"; then
  ok "build-host.sh calls the mono layout checker"
else
  no "build-host.sh must call tools/check_mono_layout.sh"
fi
if grep -q 'check_mono_layout.sh' "$here/tools/pack.sh"; then
  ok "pack.sh calls the mono layout checker on the packed MSIX"
else
  no "pack.sh must call tools/check_mono_layout.sh"
fi

echo "RESULT: $pass passed, $fail failed"
[[ "$fail" -eq 0 ]]
