#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp)
trap 'rm -f "$out"' EXIT
cc -std=gnu11 -Wall -Wextra -Werror -I tests/eeprom -I src \
  tests/eeprom/test_eeprom.c src/eeprom*.c -o "$out"
"$out"
