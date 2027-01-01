#!/bin/bash
# Builds Apple's open source XNU 6153.141.1 for its BCM2837 (Cortex-A53) target.
# Sources are downloaded from Apple's GitHub at build time; none are stored here.
set -uo pipefail
ROOT=$PWD; W=$ROOT/work; OUT=$ROOT/out; D=$W/deps
mkdir -p "$W" "$OUT" "$D"
get() { git clone -q --depth 1 -b "$1-$2" "https://github.com/apple-oss-distributions/$1" "$W/$1"; }
step() { local n=$1; shift; echo "::group::$n"; "$@" 2>&1 | tee "$OUT/$n.log" | tail -60; local r=${PIPESTATUS[0]}; echo "::endgroup::"; echo "$n exit=$r" | tee -a "$OUT/summary.txt"; return "$r"; }

get xnu 6153.141.1 || exit 1
get AvailabilityVersions 45.11 || exit 1
get libplatform 220.100.1 || exit 1
get libdispatch 1173.100.2 || exit 1

# Private copy of the SDK, so Apple's extra headers can be added to it
SDK=$W/MacOSX.sdk
cp -R "$(cd "$(xcrun -sdk macosx --show-sdk-path)" && pwd -P)" "$SDK" || exit 1

step availability make -C "$W/AvailabilityVersions" install SRCROOT="$W/AvailabilityVersions" DSTROOT="$D"
mkdir -p "$SDK/usr/local"
[ -d "$D/usr/local" ] && ditto "$D/usr/local" "$SDK/usr/local"
mkdir -p "$SDK/usr/local/include"
ditto "$W/libplatform/private" "$SDK/usr/local/include"

shopt -s nullglob
cd "$W/xnu"
for p in "$ROOT"/patches/*.patch; do patch -p1 < "$p" || exit 1; done

X=(SDKROOT="$SDK" HOST_SDKROOT="$SDK" ARCH_CONFIGS=ARM64 KERNEL_CONFIGS=DEVELOPMENT MACHINE_CONFIGS=BCM2837
   BUILD_WERROR=0 BUILD_LTO=0 DO_CTFMERGE=0 CTFCONVERT=/usr/bin/true CTFMERGE=/usr/bin/true CTFINSERT=/usr/bin/true
   OBJROOT="$W/obj" SYMROOT="$W/sym" DSTROOT="$W/dst")
step headers make "${X[@]}" installhdrs
[ -d "$W/dst" ] && ditto "$W/dst" "$SDK"

step firehose xcodebuild install -project "$W/libdispatch/libdispatch.xcodeproj" -target libfirehose_kernel \
  -sdk "$SDK" ARCHS=arm64 SRCROOT="$W/libdispatch" OBJROOT="$W/fh-obj" SYMROOT="$W/fh-sym" DSTROOT="$D"
[ -d "$D/usr/local" ] && ditto "$D/usr/local" "$SDK/usr/local"

step kernel make -k "${X[@]}" all; r=$?
grep -hE '(error|fatal error):' "$OUT"/*.log | sort | uniq -c | sort -rn | head -80 > "$OUT/errors.txt"
find "$W/obj" -name 'kernel.development.bcm2837*' -type f -size -200M -exec cp {} "$OUT/" \;
cat "$OUT/summary.txt"; echo "--- top errors"; head -30 "$OUT/errors.txt"
exit $r
