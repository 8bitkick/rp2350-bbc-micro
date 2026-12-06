#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -g -fsanitize=address,undefined -DMACHINE_MASTER=1 -I"$root/tests/sd_persist/stubs" -I"$root/src/common" "$root/tests/sd_persist/test.c" -o "$tmp/test"
cd "$tmp"
./test
