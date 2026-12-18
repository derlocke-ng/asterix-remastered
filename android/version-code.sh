#!/usr/bin/env bash
# Keep Android updates ordered by the same numeric VERSION as desktop builds.
set -eu
version=${1:-$(head -1 "$(dirname "$0")/../VERSION")}
if [[ ! $version =~ ^(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]?)\.(0|[1-9][0-9]{0,4})$ ]]; then
    echo "Expected a stable major.minor.patch with minor < 100 and patch < 100000" >&2
    exit 1
fi
code=$((BASH_REMATCH[1] * 10000000 + BASH_REMATCH[2] * 100000 + BASH_REMATCH[3]))
if (( code < 1 || code > 2100000000 )); then
    echo "Android version code out of range" >&2
    exit 1
fi
echo "$code"
