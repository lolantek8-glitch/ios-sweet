#!/bin/bash
# Build the merlin iOS 16.7.16 (20H392) root image in one go:
# mkiosroot.sh (HFS+ from the IPSW dmgs) -> fsck -> sweet-root-tweaks.py -> sha256.
# Needs sudo (loop/apfs-fuse mounts). The dmgs come from tools/ipsw-partial.py.
#   tools/merlin-mkroot.sh [OUT.img]
set -euo pipefail
cd "$(dirname "$0")/.."
I=${IPSW_DIR:-$HOME/ios-merlin/ipsw}
OUT=${1:-$HOME/ios-merlin/ios16-root-20H392-merlin.img}
if [ -e "$OUT.sha256" ]; then
	echo "$OUT is already finished; remove it and $OUT.sha256 to rebuild" >&2; exit 1
elif [ -e "$OUT" ]; then
	echo "resuming: $OUT exists (copy done), applying fsck + tweaks only"
else
	# mkiosroot's last step (fsck -n) fails on every fresh journaled volume
	# ("Volume header needs minor repair"), so its exit status is not used here;
	# the fsck -fy below repairs that and a broken copy fails the tweaks step.
	bash tools/mkiosroot.sh "$I/087-86698-044.dmg" "$I/087-86593-047.dmg" "$I/087-86715-047.dmg" "$OUT" 16G || true
	[ -e "$OUT" ] || { echo "mkiosroot.sh made no image" >&2; exit 1; }
fi
sudo fsck.hfsplus -fy "$OUT" || true	# fresh journaled volumes always report a minor header repair
m=$(mktemp -d)
sudo mount -t hfsplus -o loop,force "$OUT" "$m"
trap 'sudo umount "$m" 2>/dev/null; rmdir "$m"' EXIT
sudo python3 tools/sweet-root-tweaks.py "$m"
sync
sudo umount "$m"
trap - EXIT
rmdir "$m"
sha256sum "$OUT" | tee "$OUT.sha256"
du -h --apparent-size "$OUT"; du -h "$OUT"
echo "done: $OUT"
