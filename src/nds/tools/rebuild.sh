#!/bin/sh
# Rebuild the normal ROM. Both flag arguments apply to all translation units.
set -eu
case ${ASSETS:-} in ''|/*) ;; *) export ASSETS="$PWD/$ASSETS" ;; esac
cd "$(dirname "$0")/../../.."
make nds-clean
exec make nds EXTRA_CFLAGS="${EXTRA_CFLAGS:-} ${AUD:-} ${1:-}" EXTRA_DS_DEFS="${EXTRA_DS_DEFS:-} ${2:-}"
