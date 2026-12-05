#!/bin/sh
set -eu
repo=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
: "${NCS_ROOT:=/opt/nordic/ncs/v3.4.0}"
: "${CC:=clang}"
test_dir=$(mktemp -d "${TMPDIR:-/tmp}/dryspool-mqtt-test.XXXXXX")
trap 'rm -rf "$test_dir"' EXIT HUP INT TERM
# Override SDKROOT where the host's default SDK is newer than its compiler.
"$CC" -std=c11 -g -fsanitize=address,undefined \
  -I "$repo/firmware/tests/mqtt_fakes" -I "$repo/firmware/src" \
  -I "$NCS_ROOT/modules/lib/cjson" \
  "$repo/firmware/tests/mqtt_worker_test.c" "$NCS_ROOT/modules/lib/cjson/cJSON.c" \
  -o "$test_dir/mqtt-test"
"$test_dir/mqtt-test"
