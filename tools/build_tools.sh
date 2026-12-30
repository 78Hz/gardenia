#!/bin/sh
# The engine alone, for this computer: build/engine_test (tests/engine_test.c)
set -e
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
mkdir -p build
$CC -O2 -g -ffp-contract=off -std=c99 -Wall -Wextra -Wno-unused-function $SAN -DPLAT_HOST -Idsp -Ifm1-base/include -o build/engine_test \
  tests/engine_test.c dsp/engine.c dsp/params.c dsp/seq.c dsp/fx.c dsp/mpe.c dsp/tuning.c dsp/presets.c tools/host_stub.c -lm
echo "tools: build/engine_test"
