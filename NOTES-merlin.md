# iOS 16 on merlin (Redmi Note 9, MT6769Z) - working notes

Port of ios-sweet to the Redmi Note 9 (`merlin`). Branch `merlin` on the fork
lolantek8-glitch/ios-sweet.

## Booting our code (IMPORTANT)
- `fastboot boot` does NOT work on merlin's Xiaomi LK: every image, even stock
  LineageOS, ends in `bootreason=lk_crash` and a watchdog reboot into the flashed
  boot partition (so a stock image *looks* like it worked).
- Instead: `fastboot flash recovery shim/out/shim-boot.img && fastboot reboot recovery`.
- LineageOS rewrites `recovery` on every normal Android boot ("update recovery"):
  reflash before each test, or set `persist.vendor.recovery_update=false`.
- Recovery backup: `~/ios-merlin/backup/recovery-lineage.img` (sha256 ccfbca50...).
- LK log of the last boot: `adb root; adb shell cat /proc/pl_lk` (check `bootreason=`).

## Hardware facts (probe 2026-12-05, shim commit after 7888c3c)
- LK -> ATF enters the kernel at **EL2** (bootopt 64N2); the shim drops to EL1.
- Kernel Image.gz loaded at 0x40080000; header text_offset must be 0x80000.
- DTB at 0x4bc80000. Boot image v2, page 2048, cmdline `bootopt=64S3,32N2,64N2`.
- TOPRGU WDT_MODE 0x10007000 = 0x7d after LK (enabled); write 0x22000000|(v&~1).
- Display: OVL0 0x1400b000, SRC_CON 0x2c = 0x9 (layers 0 and 3). Visible = layer 3,
  addr 0x7d784000, pitch 4320 (1080 px, no padding). Layer n: ADDR 0xf40+0x20n,
  PITCH 0x44+0x20n. LK framebuffer region 0x7cdb0000 + 0x2250000.
- CNTFRQ 13 MHz. MIDR 0x411fd050 (A55). PARange 40-bit, 16K granule supported.
- MMU (16K, T0SZ 28) works; fill 75 ms -> 12.8 ms (NC), memory loop 34x faster.
- PSCI 1.1, SMCCC 1.1 via smc.
- GICv3: GICD 0x0c000000 (CTLR 0x12 from LK: ARE_NS + Grp1A), GICR 0x0c040000
  (stride 0x20000). vtimer INTID 27 = 30 IRQs / 300 ms as Group 1 IRQ; SGI 10/10.
- SMP VERIFIED (probe 2): CPU_ON ret 0 and all 7 secondaries report MPIDR
  0x81000100..0x81000700 (MT bit set, Aff1 = core), same layout as sweet. They enter
  at EL2 too (drop_el2 works). Results written cache-off must sit on cache lines
  CPU0 has not touched (probe 1 read stale DEAD0000).
- RAM 0x40000000 + 4 GB; clean bank 0xc0000000..0x13fff6000 for XNU.
- eMMC MSDC0 0x11230000, SD MSDC1 0x11240000, keypad 0x10010000, PMIC wrap
  0x1000d000, touch Novatek on SPI0 0x1100a000, UART0 0x11002000 (disabled).

## 2026-12-05: userspace PID 1 runs on merlin
Kernel CI 47534237312 (0082 + 0083) + ADT with `qcom,kryo470` in the CPU compatible
list + RAM-disk root `shim/out/sweet-init` (`rd=md0`): bsd_init completes,
`BSD root: md0`, `*** SWEET userspace: init running as PID 1 ***`, heartbeat.
Fixes on the way: shim EL2 setup, early console height 2048 (mapped 32 MB block),
ADT CPU compatible (SweetCPU match; without it StartIOKitMatching never returns).
Next: eMMC (MSDC0 at 0x11230000) read-only root driver, like sweet_ufs.

## MILESTONE 2026-12-05 ~17:50: iOS draws the Apple logo on the Note 9
Image ios16-root-20H392-merlin.img (sha256 332f3f2f...7c98) flashed to userdata
(last sparse piece rejected by LK, rewritten with tools/sparse-ranges.py), kernel
run 47539567930 (patches up to 0085, eMMC CMD17 reads + CMD24 writes), boot-args
rd=ufsroot0 ufsrw=1 rootrw=1 unentitled_ios_sim_launch=1 ignition_level=1
launchd_unsecure_cache=1. Apple's launchd starts the full daemon set; SpringBoard
and backboardd stay up; backboardd polls IOAcceleratorES (0 found, as upstream),
then draws the boot Apple logo through AppleCLCD. com.apple.datamigrator runs
(first-boot data migration). Next: wait for Hello; touch/keys for merlin.

## 2026-12-05 evening: red screen solved, SpringBoard loop, /product
- Persistent log works on eMMC (0087): pull it by flashing ~/ios-merlin/backup/recovery-lineage.img to recovery,
  `fastboot reboot recovery`, allow USB debugging, `tools/sweet-log-pull.sh -s SERIAL OUT.txt`; then flash the shim back.
- Red screen = iOS display-off fade wrote alpha 0; merlin OVL blends alpha and shows its red background. 0088 keeps alpha 0xff.
- cpus=8 works (merlin-flash.sh CPUS=8), Apple logo in a few minutes.
- SpringBoard SIGABRT loop: "Failed to load bounding path bitmap ... BoundingPathBitmap-1125x2436-375x812-3.00x"
  because the ADT had no /product node (research/ipsw-x/d22ap.adt was missing). Fetched DeviceTree.d22ap.im4p
  from the IPSW, unwrapped the IM4P, `lzfse -decode` -> research/ipsw-x/d22ap.adt (not in git). Testing now.

## MILESTONE 2026-12-05 ~21:30: iOS 16 LOCK SCREEN ON THE NOTE 9
Kernel 0088 + ADT with D22AP /product, cpus=8, sweetfb_noconsole=1. User saw the lock screen (black
background = PosterBoard SIGTRAP loop; layout cropped: 1125x2436 presented, centered 1080x2340 shown).
Display on/off cycles from iOS idle (no input). No photo yet. Next: merlin keys (PMIC power key,
volume keys) so the screen can be woken, then touch (Novatek SPI), then scale instead of crop.
