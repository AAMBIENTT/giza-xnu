set -e
clang --target=aarch64-none-elf -mcpu=cortex-a53 -O2 -ffreestanding -fno-builtin -fno-pic -mcmodel=small -mgeneral-regs-only -ffixed-x18 -fno-stack-protector -Wall -c ${1:-init}.c -o init.o
sed 's/DATAADDR/0x100008000/' i.ld > j.ld; ld.lld -T j.ld init.o -o init.elf; llvm-objcopy -O binary -j .text init.elf init.bin; ls -l init.bin; python3 wrap.py; file launchd; llvm-nm init.elf | grep -E ' fd| start'
[ "${1:-init}" = init ] || mv launchd $1
