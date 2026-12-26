#!/bin/sh
# Ship3out for BananaOS on the RG DS Plus: everything is in ship3out/ (launch.sh)
exec sh "$(cd "$(dirname "$0")" && pwd)/ship3out/launch.sh" "$@"
