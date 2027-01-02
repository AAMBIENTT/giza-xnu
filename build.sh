#!/bin/bash
# Builds Apple's open source XNU 6153.141.1 for its BCM2837 (Cortex-A53) target.
# Sources are downloaded from Apple's GitHub at build time; none are stored here.
set -uo pipefail
ROOT=$PWD; W=$ROOT/work; OUT=$ROOT/out; D=$W/deps
mkdir -p "$W" "$OUT" "$D"
get() { git clone -q --depth 1 -b "$1-$2" "https://github.com/apple-oss-distributions/$1" "$W/$1"; }
step() { local n=$1; shift; echo "::group::$n"; "$@" 2>&1 | tee "$OUT/$n.log" | tail -25; local r=${PIPESTATUS[0]}; echo "::endgroup::"; echo "$n exit=$r" | tee -a "$OUT/summary.txt"; return "$r"; }

get xnu 6153.141.1 || exit 1
get AvailabilityVersions 45.11 || exit 1
get libplatform 220.100.1 || exit 1
get libdispatch 1173.100.2 || exit 1
get libpthread 416.100.3 || exit 1
get hfs 522.100.5 || exit 1

# Apple's extra headers go into the runner's own SDK (this Mac is thrown away after the run)
SDK=$(cd "$(xcrun -sdk macosx --show-sdk-path)" && pwd -P)
step availability make -C "$W/AvailabilityVersions" install SRCROOT="$W/AvailabilityVersions" DSTROOT="$D"
sudo mkdir -p "$SDK/usr/local"
[ -d "$D/usr/local" ] && sudo ditto "$D/usr/local" "$SDK/usr/local"
sudo mkdir -p "$SDK/usr/local/include"
sudo ditto "$W/libplatform/private" "$SDK/usr/local/include"

sudo mkdir -p "$SDK/usr/local/include/kernel/os"
# same switches libdispatch's own project uses when it installs these for the kernel
for h in "$W"/libdispatch/os/firehose_*private.h; do
  xcrun unifdef -DKERNEL=1 -DOS_FIREHOSE_SPI=1 -DOS_VOUCHER_ACTIVITY_SPI_TYPES=1 -UOS_VOUCHER_ACTIVITY_SPI "$h" > "$W/h.tmp"
  sudo cp "$W/h.tmp" "$SDK/usr/local/include/kernel/os/$(basename "$h")"
done
mkdir -p "$W/tc" && cp "$SDK/usr/include/TargetConditionals.h" "$W/tc/"

shopt -s nullglob
cd "$W/xnu"
# compiler switch that newer clang no longer accepts
sed -i '' '/enable-trivial-auto-var-init-zero-knowing/d' makedefs/MakeInc.def
# target the real core; otherwise clang assumes an M1 and emits ARMv8.1+ atomics
sed -i '' 's/-DARM64_BOARD_CONFIG_BCM2837$/-DARM64_BOARD_CONFIG_BCM2837 -mcpu=cortex-a53/' makedefs/MakeInc.def
grep -n 'BCM2837 ' makedefs/MakeInc.def
# newer iig picks the architecture itself and rejects -arch
sed -i '' 's/-- ${OTHER_IIG_CFLAGS}/-- $(filter-out -arch arm64,${OTHER_IIG_CFLAGS})/' iokit/DriverKit/Makefile
# newer iig emits an extra IORPC field (DriverKit only, unused on this board)
perl -pi -e 's/^(\s*IORPCMessageMach \* reply;)/$1\n\tIORPCMessage     * kernelContent;/' iokit/DriverKit/IORPC.h iokit/IOKit/IORPC.h
perl -pi -e 's/^(\t\$\(IIG\).*)$/$1\n\tperl -pi -e "s{::CreateWithTypeName\\(}{::Create(}; s{^\\s+typeName(\\.get\\(\\))?,\\s*\\\$\$}{\\n}" \$(patsubst %.h,%.iig.cpp,\$@)/' iokit/DriverKit/Makefile
sed -n 41,46p iokit/DriverKit/Makefile
# newer clang prints one-character .ascii strings as .byte, which hides single-digit
# structure offsets from the assym.s generator; a leading $ (already stripped by sed) avoids it
perl -pi -e 's/\.ascii \\"%0\\"/.ascii \\"\$%0\\"/' osfmk/arm64/genassym.c
grep -n 'ascii' osfmk/arm64/genassym.c
perl -pi -e 's/\bNULL\b/false/ if $. == 3619' iokit/Kernel/IOPMrootDomain.cpp; sed -n 3619p iokit/Kernel/IOPMrootDomain.cpp
# lldb macro checks are Python 2 and only matter for debugging from a Mac
printf '#!/usr/bin/env python3\n' > tools/lldbmacros/core/syntax_checker.py
# our board driver: compiled in, and matched ahead of Apple's panic-only fallback
cp "$ROOT/files/GizaPlatform.cpp" iokit/Kernel/GizaPlatform.cpp; cp "$ROOT/files/GizaDisplay.cpp" iokit/Kernel/GizaDisplay.cpp; cp "$ROOT/files/GizaKeys.cpp" iokit/Kernel/GizaKeys.cpp; cp "$ROOT/files/GizaGPU.cpp" iokit/Kernel/GizaGPU.cpp; cat "$ROOT/files/giza_port.inc" >> osfmk/ipc/ipc_port.c
perl -0pi -e 's/(\nkern_return_t\nexception_triage\()/\nstatic void giza_crash(exception_type_t, mach_exception_data_t);$1/; s/(\treturn exception_triage_thread\(exception, code, codeCnt, thread\);\n\})/\tgiza_crash(exception, code);\n$1/' osfmk/kern/exception.c; cat "$ROOT/files/giza_crash.inc" >> osfmk/kern/exception.c; grep -c giza_crash osfmk/kern/exception.c
perl -pi -e 's{^(iokit/Kernel/IOPlatformExpert\.cpp\s.*)$}{$1\niokit/Kernel/GizaPlatform.cpp\t\t\t\toptional iokitcpp\niokit/Kernel/GizaDisplay.cpp\t\t\t\toptional iokitcpp\niokit/Kernel/GizaKeys.cpp\t\t\t\toptional iokitcpp\niokit/Kernel/GizaGPU.cpp\t\t\t\toptional iokitcpp}' iokit/conf/files
perl -0pi -e "s/(const char \* gIOKernelConfigTables =\s*\n\s*\"\(\")/\$1\n    \"   {\"\n    \"     'IOClass'         = GizaPlatformExpert;\"\n    \"     'IOProviderClass' = IOPlatformExpertDevice;\"\n    \"     'IONameMatch'     = bcm2837;\"\n    \"     'IOProbeScore'    = 10000:32;\"\n    \"   },\"/" iokit/KernelConfigTables.cpp
sed -n '36,52p' iokit/KernelConfigTables.cpp; grep -n Giza iokit/conf/files
# start the plug-ins as soon as IOKit's allocator is up (the real ones load as kexts about here)
perl -0pi -e 's/(\nvoid\nStartIOKit\()/\nextern "C" void giza_kec_init(void);\n$1/; s/(\n\tIOLibInit\(\);\n)/$1\tgiza_kec_init();\n/' iokit/Kernel/IOStartIOKit.cpp
python3 "$ROOT/files/patch_memdev.py" bsd/dev/memdev.c
# restart: filesystems are already synced here; giza has no power tree for the normal path to wait on
perl -pi -e 's/^(\s*printf\("MACH Reboot\\n"\);)/$1\n\t\t{ extern int (*PE_halt_restart)(unsigned int); if (PE_halt_restart) { PE_halt_restart(1); } }/' osfmk/arm64/machine_routines.c; grep -n -A1 'MACH Reboot' osfmk/arm64/machine_routines.c
perl -0pi -e 's/(\nbsd_init\(void\)\n\{\n)/$1\textern void giza_wait_platform(void);\n\tgiza_wait_platform();\n/' bsd/kern/bsd_init.c; grep -n giza_wait bsd/kern/bsd_init.c
# mockfs truncates the memory device's page number to 32 bits, which breaks on arm64 kernel addresses
perl -pi -e 's/uint32_t(\s+mi_base;)/uint64_t$1/' bsd/sys/disk.h
perl -pi -e 's/uint32_t(\s+mockfs_memdev_base;)/uint64_t$1/' bsd/miscfs/mockfs/mockfs.h
grep -n 'mi_base;' bsd/sys/disk.h; grep -n 'memdev_base;' bsd/miscfs/mockfs/mockfs.h
# no filesystem kexts exist here, so don't hold the boot 30 s for them
perl -pi -e 's/(waitForMatchingService\(matching, )30ULL/${1}1ULL/' iokit/bsddev/IOKitBSDInit.cpp; grep -n 'waitForMatchingService(matching' iokit/bsddev/IOKitBSDInit.cpp
# register HFS+ just before the kernel looks for its root
perl -0pi -e 's/(\n\tif \(mountAttempts\+\+\) \{)/\n\t{ extern int giza_hfs_start(void); giza_hfs_start(); }\n$1/' iokit/bsddev/IOKitBSDInit.cpp; grep -n giza_hfs iokit/bsddev/IOKitBSDInit.cpp
# mockfs accepts any device and is tried first, so only use it when booted with mockfs=1
perl -0pi -e 's/(\nmockfs_mountroot\(mount_t mp, vnode_t rvp, __unused vfs_context_t ctx\)\n\{\n)/$1\textern boolean_t PE_parse_boot_argn(const char *, void *, int);\n\tint giza_mock = 0;\n\tif (!PE_parse_boot_argn("mockfs", &giza_mock, sizeof(giza_mock)) || !giza_mock) { return EINVAL; }\n/' bsd/miscfs/mockfs/mockfs_vfsops.c; grep -n giza_mock bsd/miscfs/mockfs/mockfs_vfsops.c
# let the kernel boot a single executable from a memory device
sed -i '' 's/FILESYS_BASE fdesc \]/FILESYS_BASE fdesc mockfs ]/' config/MASTER.arm64.bcm2837; grep -n mockfs config/MASTER.arm64.bcm2837
grep -n 'giza_' iokit/Kernel/IOStartIOKit.cpp
# Python 2 script ported to Python 3
cp "$ROOT/files/makekdebugevents.py" bsd/kern/makekdebugevents.py
for p in "$ROOT"/patches/*.patch; do patch -p1 < "$p" || exit 1; done

# Values Apple's internal embedded_device_map tool would normally supply
X=(SDKROOT=macosx HOST_SDKROOT=macosx SDKVERSION=11.0
   EMBEDDED_DEVICE_MAP=/usr/bin/true ARCH_STRING_FOR_CURRENT_MACHINE_CONFIG=arm64 WILL_BUILD_STATIC_KC=0
   ARCH_CONFIGS=ARM64 KERNEL_CONFIGS=DEVELOPMENT MACHINE_CONFIGS=BCM2837
   BUILD_WERROR=0 BUILD_LTO=0 DO_CTFMERGE=0 CTFCONVERT=/usr/bin/true CTFMERGE=/usr/bin/true CTFINSERT=/usr/bin/true
   OBJROOT="$W/obj" SYMROOT="$W/sym" DSTROOT="$W/dst")
step headers make -k "${X[@]}" installhdrs
[ -d "$W/dst" ] && sudo ditto "$W/dst" "$SDK"

step exporthdrs make "${X[@]}" exporthdrs

# firehose helper: one source file, compiled directly against the kernel's own headers
firehose() {
  local E="$W/obj/EXPORT_HDRS" I=()
  for c in osfmk bsd libkern iokit pexpert libsa security san; do I+=(-I "$E/$c" -I "$W/xnu/$c"); done
  cd "$W/libdispatch" && xcrun -sdk macosx clang -arch arm64 -mcpu=cortex-a53 -mmacosx-version-min=11.0 -mkernel -nostdinc -O2 -std=gnu11 \
    -DKERNEL=1 -DKERNEL_PRIVATE=1 -DPRIVATE=1 -DAPPLE -D__MACHO__=1 -DLP64 -DPAGE_SIZE_FIXED -DDISPATCH_USE_DTRACE=0 -DXNU_TARGET_OS_OSX -DARM64_BOARD_CONFIG_BCM2837 \
    -I . -I src -I src/firehose -I "$W/libplatform/private/os" -I "$W/libplatform/private" -I "$W/xnu/libkern/firehose" \
    "${I[@]}" -I "$W/xnu/EXTERNAL_HEADERS" -I "$W/tc" -w -c src/firehose/firehose_buffer.c -o "$W/firehose.o" &&
  sudo mkdir -p "$SDK/usr/local/lib/kernel" &&
  sudo xcrun libtool -static -o "$SDK/usr/local/lib/kernel/libfirehose_kernel.a" "$W/firehose.o"
}
step firehose firehose
cd "$W/xnu"

# stand-ins for the closed kec kexts, plus Apple's published pthread kernel code
plugins() {
  local E="$W/obj/EXPORT_HDRS" K="$W/dst/System/Library/Frameworks/Kernel.framework" S="$W/dst/System/Library/Frameworks/System.framework" I=() f o=()
  for c in osfmk bsd libkern iokit pexpert libsa security san; do I+=(-I "$E/$c" -I "$W/xnu/$c"); done
  local C=(xcrun -sdk macosx clang -arch arm64 -mcpu=cortex-a53 -mmacosx-version-min=11.0 -mkernel -nostdinc -O2 -std=gnu11 -fno-builtin -momit-leaf-frame-pointer -fno-strict-aliasing
    -DKERNEL=1 -DKERNEL_PRIVATE=1 -DPRIVATE=1 -DAPPLE -D__MACHO__=1 -DLP64 -DPAGE_SIZE_FIXED -Darm64 -DARM64 -D__ARM64__ -DXNU_TARGET_OS_OSX -DARM64_BOARD_CONFIG_BCM2837 -w -Wno-error=int-conversion -ferror-limit=40)
  "${C[@]}" -DXNU_KERNEL_PRIVATE=1 "${I[@]}" -I "$W/xnu/EXTERNAL_HEADERS" -I "$W/tc" -c "$ROOT/files/giza_kec.c" -o "$W/giza_kec.o" || return 1
  "${C[@]}" -DXNU_KERNEL_PRIVATE=1 "${I[@]}" -I "$W/xnu/EXTERNAL_HEADERS" -I "$W/tc" -c "$ROOT/files/giza_policy.c" -o "$W/giza_policy.o" || return 1
  "${C[@]}" -DXNU_KERNEL_PRIVATE=1 "${I[@]}" -I "$W/xnu/EXTERNAL_HEADERS" -I "$W/tc" -c "$ROOT/files/giza_touch.c" -o "$W/giza_touch.o" || return 1
  "${C[@]}" -DXNU_KERNEL_PRIVATE=1 "${I[@]}" -I "$W/xnu/EXTERNAL_HEADERS" -I "$W/tc" -c "$ROOT/files/giza_gpu.c" -o "$W/giza_gpu.o" || return 1
  "${C[@]}" -DXNU_KERNEL_PRIVATE=1 "${I[@]}" -I "$W/xnu/EXTERNAL_HEADERS" -I "$W/tc" -c "$ROOT/files/giza_card.c" -o "$W/giza_card.o" || return 1
  o+=("$W/giza_kec.o" "$W/giza_policy.o" "$W/giza_touch.o" "$W/giza_gpu.o" "$W/giza_card.o")
  for f in kern_init kern_support kern_synch; do
    "${C[@]}" -DXNU_KERNEL_PRIVATE -DMACH_KERNEL_PRIVATE -DABSOLUTETIME_SCALAR_TYPE -DNEEDS_SCHED_CALL_T -D__PTHREAD_EXPOSE_INTERNALS__ -Dcurrent_uthread=pt_current_uthread -Dpthread_kern=pt_pthread_kern \
      -I "$K/PrivateHeaders" -I "$K/Headers" -I "$S/PrivateHeaders" -I "$S/Headers" -I "$W/xnu/EXTERNAL_HEADERS" -I "$W/tc" \
      -I "$W/libpthread" -I "$W/libpthread/pthread" -I "$W/libpthread/private" -idirafter "$E/bsd" -idirafter "$E/osfmk" -idirafter "$E/libkern" -idirafter "$W/xnu/bsd" -idirafter "$W/xnu/osfmk" -c "$W/libpthread/kern/$f.c" -o "$W/pt_$f.o" || return 1
    o+=("$W/pt_$f.o")
  done
  # Apple's open source HFS+
  mkdir -p "$W/hfsobj"
  for f in "$W"/hfs/core/*.c "$W"/hfs/hfs_encodings/*.c "$ROOT/files/giza_hfs.c"; do
    "${C[@]}" -Wno-error=implicit-function-declaration -Wno-error=incompatible-function-pointer-types -include "$ROOT/files/giza-hfs-config.h" \
      -I "$ROOT/files/hinc" -I "$W/hfs/core" -I "$W/hfs/hfs_encodings" -I "$W/hfs/fs" -I "$K/PrivateHeaders" -I "$K/Headers" -I "$S/PrivateHeaders" -I "$S/Headers" \
      -I "$W/xnu/EXTERNAL_HEADERS" -I "$W/tc" -idirafter "$E/bsd" -idirafter "$E/osfmk" -idirafter "$E/libkern" -idirafter "$W/xnu/bsd" -idirafter "$W/xnu/osfmk" \
      -c "$f" -o "$W/hfsobj/$(basename "$f" .c).o" || return 1
  done
  o+=("$W"/hfsobj/*.o)
  sudo xcrun libtool -static -o "$SDK/usr/local/lib/kernel/libfirehose_kernel.a" "$W/firehose.o" "${o[@]}"
}
tar czf "$OUT/hdrs.tgz" -C "$W" obj/EXPORT_HDRS dst/System/Library/Frameworks tc
step plugins plugins || { grep -E 'error' "$OUT/plugins.log" | head -60; }

step kernel make -k "${X[@]}" all; r=$?
grep -hE '(error|fatal error):' "$OUT"/*.log | sort | uniq -c | sort -rn | head -80 > "$OUT/errors.txt"
cp "$W"/obj/DEVELOPMENT_ARM64_BCM2837/kernel.development.bcm2837{,.unstripped} "$OUT/"
echo "--- failed targets"; grep -hE '\*\*\* \[' "$OUT"/*.log | sort | uniq -c | head -40
echo "--- kernel tail"; tail -40 "$OUT/kernel.log" | cut -c1-400; ls -lR "$W/obj" | grep -E "kernel\.dev|mach_kernel|\.a$" | head; echo "--- assym"; f=$(find "$W/obj" -name assym.s | head -1); wc -l "$f"; head -5 "$f"; grep -E 'SS_FLAVOR|SS64_X0|CPU_ISTACKPTR' "$f"
g=$(find "$W/obj" -name genassym.o | head -1); grep -nE -A4 'SS_FLAVOR|CPU_ISTACKPTR' "$g" | head -20
echo "--- firehose"; grep -A3 error: "$OUT/firehose.log" | head -20
echo "--- real faults"; grep -hE '(error|fatal error|Undefined symbols|ld:|dyld)' "$OUT/kernel.log" | grep -vE 'instantiation|ferror|Wno-error|^ *[0-9]+ \||DEFINITION__|warning:' | grep -E 'error:|Undefined|ld:|dyld' | sed 's#/Users/runner/work/giza-xnu/giza-xnu/work/##g' | awk '!s[$0]++' | head -90
cat "$OUT/summary.txt"; echo "--- end"
exit $r
