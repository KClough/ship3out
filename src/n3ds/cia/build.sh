#!/usr/bin/env bash
# build/3ds/ship3out.elf -> build/3ds/ship3out.cia with the HOME menu banner and icon in this folder.
# Needs smdhtool (devkitPro 3dstools) and makerom (github.com/3DSGuy/Project_CTR); MAKEROM=<path> if it is not on the PATH.
set -euo pipefail
cd "$(dirname "$0")/../../.."
D=src/n3ds/cia B=build/3ds
smdh=$(mktemp); trap 'rm -f "$smdh"' EXIT
smdhtool --create "ship3out" "WipEout 3 Special Edition" "ship3out port" $D/icon.png "$smdh"
"${MAKEROM:-makerom}" -f cia -o $B/ship3out.cia -elf $B/ship3out.elf -rsf $D/ship3out.rsf -icon "$smdh" -banner $D/banner.bnr -exefslogo -target t
perl $D/check.pl $B/ship3out.cia $D/banner.bnr "$smdh" 000400000F7E0300
