#!/bin/bash
# Download a CI kernel, pack it with the merlin ADT into the shim, flash it to
# recovery and start it. The phone must be in fastboot.
# usage: [RD=root.img] tools/merlin-flash.sh RUN_ID|- [extra boot-args]   (- = reuse xnu/out)
set -euo pipefail
cd "$(dirname "$0")/.."
RUN=$1; shift || true
ARGS="debug=0xc serial=3 cpus=${CPUS:-8} sweetfb_hz=${FBHZ:-30} keepsyms=1 -enable_kprintf_spam -noprogress wdt=-1 wdt_test=no_user_checkin sweetkeys=${KEYS:-1} sweettouch=0 sweetusb=0 $*"
F=${FASTBOOT:-$HOME/Android/Sdk/platform-tools/fastboot}
if [ "$RUN" != - ]; then
	rm -rf xnu/out && mkdir -p xnu/out
	gh run download "$RUN" -R lolantek8-glitch/ios-sweet -n xnu-kernel -D xnu/out
	gunzip -f xnu/out/kernel.development.sweet.gz
fi
[ -n "${RD:-}" ] && ARGS="$ARGS rd=md0"
python3 tools/mkadt.py shim/out/merlin.adt
python3 tools/mkpayload.py xnu/out/kernel.development.sweet shim/out/merlin.adt shim/out/payload.bin --cmdline "$ARGS" ${RD:+--ramdisk "$RD"} >/dev/null
(cd shim && ./build.sh ../shim/out/payload.bin | grep shim-boot.img)
$F devices | grep -q fastboot || { echo "phone not in fastboot" >&2; exit 1; }
$F flash recovery shim/out/shim-boot.img
$F reboot recovery
