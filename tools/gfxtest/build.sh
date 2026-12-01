#!/bin/bash
# Regenerate the art and build the graphics gallery ROM (tools/gfxtest/gfxtest.sms).
# Pass "run" to open it in Emulicious afterwards.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"

python3 "$ROOT/tools/gen_art.py"
python3 "$ROOT/tools/png2sms.py"

mkdir -p "$HERE/build"
cd "$HERE/build"
assets2banks "$ROOT/assets" --compile
sdcc -c -mz80 --opt-code-speed ../main.c
# The linker warns "Conflicting sdcc options" because SMSlib.lib was built with
# an older SDCC that labels the same calling convention differently, and exits
# non-zero. Same as banks/_compile.sh: tolerate it and check for the output.
rm -f gfxtest.ihx
set +e
sdcc -o gfxtest.ihx -mz80 --no-std-crt0 --data-loc 0xC000 \
    -Wl-b_BANK2=0x28000 \
    "$ROOT/lib/crt0_sms.rel" main.rel bank2.rel SMSlib.lib 2>&1 \
    | grep -v -e 'Conflicting sdcc options' -e 'sdcccall(1)" in module' -e '"-mz80" in module'
set -e
[ -f gfxtest.ihx ] || { echo "link failed"; exit 1; }
makesms -pp gfxtest.ihx ../gfxtest.sms
echo "built tools/gfxtest/gfxtest.sms"

if [ "$1" = "run" ]; then
    java -jar "$ROOT/emulicious/Emulicious.jar" "$HERE/gfxtest.sms"
fi
