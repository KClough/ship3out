#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
exec make -f src/nds/build.mk ds-extra "$@"
