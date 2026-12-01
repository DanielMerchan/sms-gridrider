#!/bin/bash
# Build the playable prototype ROM (tools/playtest/playtest.sms).
#   build.sh        build
#   build.sh run    build and open in Emulicious
#   AUTOTEST=1 build.sh   self-playing build (CPU drives both cycles)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"

python3 "$ROOT/tools/gen_art.py"
python3 "$ROOT/tools/png2sms.py"

mkdir -p "$HERE/build"
cd "$HERE/build"
assets2banks "$ROOT/assets" --compile
sdcc -c -mz80 --opt-code-speed ${AUTOTEST:+-DAUTOTEST} ../main.c
# Same linker noise as banks/_compile.sh: SMSlib.lib was built with an older
# SDCC, so sdcc warns and exits non-zero. Tolerate it and check the output.
rm -f playtest.ihx
set +e
sdcc -o playtest.ihx -mz80 --no-std-crt0 --data-loc 0xC000 \
    -Wl-b_BANK2=0x28000 \
    "$ROOT/lib/crt0_sms.rel" main.rel bank2.rel SMSlib.lib 2>&1 \
    | grep -v -e 'Conflicting sdcc options' -e 'sdcccall(1)" in module' -e '"-mz80" in module'
set -e
[ -f playtest.ihx ] || { echo "link failed"; exit 1; }
makesms -pp playtest.ihx ../playtest.sms
echo "built tools/playtest/playtest.sms"

if [ "$1" = "run" ]; then
    java -jar "$ROOT/emulicious/Emulicious.jar" "$HERE/playtest.sms"
fi
