#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
cc -O2 -g -fsanitize=address,undefined -I src/cores/beebjit tests/beeb_bank_switch/metadata_test.c src/cores/beebjit/jit_metadata.c -o "$out/test"
"$out/test"
