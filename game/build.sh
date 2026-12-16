#!/bin/bash
# Build GRIDRIDER (game/gridrider.sms).
#   build.sh        regenerate art, build
#   build.sh run    build and open in Emulicious
# Test builds:
#   AUTOTEST=6 build.sh      self-playing campaign from level index 6 (0-based);
#                            the CPU also drives player 1 and lives never run out
#   AUTOTEST=v3 build.sh     self-playing 2P versus on arena index 3
#   AUTOTEST=menu build.sh   boot straight into the menu
#   AUTOTEST=menu3 build.sh  the same, in versus (menu4: against the CPU)
#   AUTOTEST=end build.sh    the screen for finishing the campaign
# EXTRA="-DFORCE_PAL" adds defines to any build (this one: 50 Hz timing).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"

python3 "$ROOT/tools/gen_art.py"
python3 "$ROOT/tools/png2sms.py"
python3 "$ROOT/tools/music.py"

rm -rf "$HERE/build"
mkdir -p "$HERE/build"
cd "$HERE/build"
assets2banks "$ROOT/assets" --compile

# One header for every bank assets2banks produced, and matching linker args.
BANK_ARGS=()
: > banks.h
for rel in bank*.rel; do
    n="${rel#bank}"; n="${n%.rel}"
    echo "#include \"bank$n.h\"" >> banks.h
    # The file name counts in decimal, the address needs hexadecimal.
    BANK_ARGS+=("-Wl-b_BANK$n=$(printf '0x%X8000' "$n")")
done

DEFS=()
if [ "$AUTOTEST" = end ]; then
    DEFS=(-DAUTOEND=1)
elif [ "${AUTOTEST#menu}" != "$AUTOTEST" ]; then
    row="${AUTOTEST#menu}"
    DEFS=(-DAUTOMENU="${row:-0}")
elif [ "${AUTOTEST#v}" != "$AUTOTEST" ]; then
    DEFS=(-DAUTOTEST -DAUTOTEST_VERSUS -DAUTOTEST_LEVEL="${AUTOTEST#v}")
elif [ -n "$AUTOTEST" ]; then
    DEFS=(-DAUTOTEST -DAUTOTEST_LEVEL="$AUTOTEST")
fi

# --max-allocs-per-node: let the compiler search longer for a good use of the
# registers (the default is 3000). About 7 % less time a frame and 700 bytes
# less code, for a build of 40 seconds instead of 11. QUICK=1 skips it.
[ -n "$QUICK" ] || DEFS+=(--max-allocs-per-node 50000)
sdcc -c -mz80 --opt-code-speed "${DEFS[@]}" $EXTRA ../main.c
# SMSlib.lib was built with an older SDCC, so the linker prints "Conflicting
# sdcc options" and exits non-zero. Tolerate it and check for the output.
set +e
sdcc -o gridrider.ihx -mz80 --no-std-crt0 --data-loc 0xC000 \
    "${BANK_ARGS[@]}" \
    "$ROOT/lib/crt0_sms.rel" main.rel bank*.rel SMSlib.lib 2>&1 \
    | grep -v -e 'Conflicting sdcc options' -e 'sdcccall(1)" in module' -e '"-mz80" in module'
set -e
[ -f gridrider.ihx ] || { echo "link failed"; exit 1; }
makesms -pp gridrider.ihx ../gridrider.sms
echo "built game/gridrider.sms"

if [ "$1" = "run" ]; then
    java -jar "$ROOT/emulicious/Emulicious.jar" "$HERE/gridrider.sms"
fi
