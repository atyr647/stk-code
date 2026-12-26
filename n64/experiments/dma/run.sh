#!/bin/sh
# N64_INST=... ./run.sh
cd "$(dirname "$0")" && make >/dev/null && LOG_UNTIL='TEST done' ../../tools/ares_run.sh "$PWD/dmatest.z64" /tmp/dmatest.png 120 >/dev/null; grep -a TEST /tmp/dmatest.log
