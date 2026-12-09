#!/bin/bash
# dev: the client of `--dev FIFO` (include/wipe/dev.h); goes with the harness.
#
#   tools/dev.sh FIFO COMMAND...
#
# Sends each COMMAND as a line, waits until the window has done them all
# (a `step` or `until` included) and prints its answers.  Gives up after
# DEV_TIMEOUT seconds (default 600) or when nothing reads FIFO any more.
set -u
if [ $# -lt 2 ]; then
    echo "usage: $0 FIFO COMMAND..." >&2
    exit 2
fi
fifo=$1
shift
out=$fifo.out
[ -p "$fifo" ] && [ -f "$out" ] && fuser -s "$fifo" 2>/dev/null || { echo "$0: no harness listening on $fifo" >&2; exit 1; }
token="done $$.$RANDOM"
start=$(($(stat -c %s "$out") + 1))
{ printf '%s\n' "$@"; printf 'echo %s\n' "$token"; } > "$fifo"
answers() { tail -c +"$start" "$out" | grep -vxF "dev: $token"; true; }
finished() { tail -c +"$start" "$out" | grep -qxF "dev: $token"; }
deadline=$((SECONDS + ${DEV_TIMEOUT:-600}))
until finished; do
    if ! fuser -s "$fifo" 2>/dev/null; then
        finished && break
        answers
        # `quit` may end the run before the end of the commands is answered.
        for c in "$@"; do [ "$c" = quit ] && exit 0; done
        echo "$0: the run ended before the end of the commands" >&2
        exit 1
    fi
    if [ $SECONDS -ge $deadline ]; then
        answers
        echo "$0: no answer to the end of the commands in ${DEV_TIMEOUT:-600}s" >&2
        exit 1
    fi
    sleep 0.1
done
answers
