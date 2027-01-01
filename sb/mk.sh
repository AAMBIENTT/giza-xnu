set -e; python3 tbd.py $1.c; clang --target=arm64-apple-ios13.1 -mcpu=cortex-a53 -O1 -ffreestanding -fno-stack-protector -w -c $1.c -o $1.o; ln -sf /usr/bin/lld ld64.lld; ./ld64.lld -arch arm64 -platform_version ios 13.1 13.1 -o $1 $1.o *.tbd -no_fixup_chains -adhoc_codesign; ls -l $1
case "$1" in lab|demo|ddbg) python3 ../sign.py $1 giza.$1 com.apple.QuartzCore.displayable-context;; esac
