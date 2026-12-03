#!/bin/sh
# Builds and runs the host-side tests for the watch app's pure logic.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/test
cc -std=c11 -Wall -Wextra -Werror -I test/host -I src/c \
  test/test_main.c test/fake_persist.c \
  src/c/combos.c src/c/settings.c src/c/session.c \
  -o build/test/run_tests
./build/test/run_tests
