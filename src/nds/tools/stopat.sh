#!/bin/sh
# stopat.sh OUTDIR FIELD [extra flags] [frames]: build stopping at FIELD with scripted input, run, save png
set -eu
tools=$(cd "$(dirname "$0")" && pwd)
out=${1:?usage: stopat.sh OUTDIR FIELD [flags] [frames]}
field=${2:?missing field}
"$tools/rebuild.sh" "-DDS_SCRIPTED_INPUT ${3:-}" "-DDS_SCRIPTED_INPUT -DDS_STOP_FIELD=$field ${3:-}"
PRESS_EVERY=0 SCREEN=top "$tools/run.sh" "$out" "${4:-8000}"
grep -F "stopped at field $field" "$out/log.txt"
