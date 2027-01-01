set -e
F="-I /home/claude/giza-xnu/files --target=aarch64-none-elf -mcpu=cortex-a53 -O2 -ffreestanding -fpie -mcmodel=tiny -mgeneral-regs-only -mstrict-align -fno-builtin -fno-stack-protector -fno-vectorize -fno-slp-vectorize -Wall -Wno-unused-function"
clang $F -c start.S -o start.o; clang $F -c main.c -o main.o; ld.lld -T l.ld start.o main.o -o t.elf; llvm-objcopy -O binary t.elf t.bin; ls -l t.bin; llvm-readelf -r t.elf | tail -1; python3 pack.py /mnt/user-data/uploads/d9146a00-boot.emmc.win
