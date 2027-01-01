L=$(python3 -c "import json;d=json.load(open('layout.json'));print(hex(d['load']),hex(d['entry']),hex(d['ba']))"); set -- $L
clang --target=aarch64-none-elf -DENTRY=$2 -DBOOTARGS=$3 -c stub.S -o stub.o && ld.lld -Ttext 0x80000 stub.o -o stub.elf && llvm-objcopy -O binary stub.elf stub.bin
timeout ${T:-25} qemu-system-aarch64 -M raspi3b -kernel stub.bin -device loader,file=blob.bin,addr=$1,force-raw=on -display none -serial null -serial file:uart.txt -monitor none -d int,guest_errors -D q.log -no-reboot $X
