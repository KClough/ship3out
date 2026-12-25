#!/bin/sh
set -eu
case ${ASSETS:-} in ''|/*) ;; *) export ASSETS="$PWD/$ASSETS" ;; esac
cd "$(dirname "$0")/../.."
if [ ! -f build/nds/sim_record.c ]; then
    echo 'Generate the replay first: python3 src/nds/tools/sim_record.py LOG build/nds/sim_record.c' >&2
    exit 1
fi
exec make nds SIM=1 "$@"
