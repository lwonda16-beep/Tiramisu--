#!/usr/bin/env bash
# tiramisu/tools/check_mono_layout.sh — a packaged Mono framework must hold
# REAL assemblies, not symlinks.
#
# Debian/Ubuntu ship /usr/lib/mono/4.5/System.dll, System.Core.dll,
# System.Xml.dll, System.Configuration.dll, System.Security.dll,
# System.Numerics.dll, Mono.Security.dll and Mono.Btls.Interface.dll as
# symlinks into ../gac. `cp -r` preserves them as links and `makemsix` drops
# links, so v0.2.71.0 shipped a package with no System.dll at all: on device
# mono_set_dirs(<install>) made Mono probe <install>/mono/4.5/System.dll,
# fail, and every FNA/managed XNA title died with BadImageFormatException
# ("Could not load file or assembly 'System, Version=4.0.0.0'") ->
# TerminateProcess(3). That is the Celeste regression (issue #27).
#
# Both build-host.sh (layout) and pack.sh (packed MSIX round-trip) call this
# same script, so the rule cannot drift between the two.
#
# usage: check_mono_layout.sh <mono-dir> [--msix]
#   <mono-dir> is the directory that CONTAINS 4.5/ (e.g. out/layout/mono or
#   <extracted msix>/mono).
# exit 0 = every required assembly is a real regular file > 64 KB
# exit 6 = a required assembly is missing, a symlink, or implausibly small
set -euo pipefail

mono="${1:-}"
if [[ -z "$mono" ]]; then
  echo "usage: check_mono_layout.sh <mono-dir>" >&2
  exit 2
fi

[[ -d "$mono/4.5" ]] || {
  echo "FAIL mono layout: $mono/4.5 is missing (no framework in the package)" >&2
  exit 6
}

# The four assemblies every FNA/managed-XNA title touches at startup. These
# are exactly the four v0.2.71.0 was missing.
fail=0
for asm in mscorlib System System.Core System.Xml; do
  f="$mono/4.5/$asm.dll"
  if [[ ! -e "$f" ]]; then
    echo "FAIL mono layout: $f is missing" >&2
    fail=1
    continue
  fi
  if [[ -L "$f" ]]; then
    echo "FAIL mono layout: $f is a symlink (copy with 'cp -rL'; makemsix drops links)" >&2
    fail=1
    continue
  fi
  if [[ ! -f "$f" ]]; then
    echo "FAIL mono layout: $f is not a regular file" >&2
    fail=1
    continue
  fi
  size=$(stat -c %s "$f" 2>/dev/null || echo 0)
  # A real 4.5-profile facade is 60-1200 KB. Anything under 64 KB is a stub
  # or a truncated copy.
  if [[ "$size" -lt 65536 ]]; then
    echo "FAIL mono layout: $f is $size bytes (expected > 65536: truncated/dereferenced copy)" >&2
    fail=1
  fi
done

# A layout must never carry a symlink anywhere under 4.5: that is the exact
# shape that produced the regression, so catch the other facades too.
links=$(find "$mono/4.5" -type l 2>/dev/null | head -5)
if [[ -n "$links" ]]; then
  echo "FAIL mono layout: symlink(s) under 4.5 (makemsix drops them):" >&2
  echo "$links" >&2
  fail=1
fi

[[ "$fail" -eq 0 ]] || exit 6
echo "OK mono layout: mscorlib/System/System.Core/System.Xml are real files in $mono/4.5"
