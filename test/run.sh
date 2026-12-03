#!/bin/sh
# Builds and runs the host-side tests: the watch app's pure C logic, then the
# phone-side timeline pin builder (when Node is installed).
set -e
cd "$(dirname "$0")/.."
mkdir -p build/test
cc -std=c11 -Wall -Wextra -Werror -I test/host -I src/c \
  test/test_main.c test/fake_persist.c test/fake_wakeup.c \
  src/c/combos.c src/c/settings.c src/c/session.c src/c/history.c src/c/reminder.c \
  -o build/test/run_tests
# Local time is UTC in the tests, so dates and times are predictable.
TZ=UTC ./build/test/run_tests
if command -v node >/dev/null 2>&1; then
  TZ=UTC node test/pins.test.js
else
  echo "node not found: skipped test/pins.test.js"
fi
