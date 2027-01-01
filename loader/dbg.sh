#!/bin/bash
# stop at first panic, print message, args and a symbolised backtrace
A=$(llvm-nm ../xnu.macho | awk '$3=="_panic"||$3=="_panic_with_options"||$3=="_panic_context"{print "0x"$1}')
python3 mk.py 608 >/dev/null; L=$(python3 -c "import json;d=json.load(open('layout.json'));print(hex(d['load']),hex(d['entry']),hex(d['ba']))"); set -- $L
clang --target=aarch64-none-elf -DENTRY=$2 -DBOOTARGS=$3 -c stub.S -o stub.o && ld.lld -Ttext 0x80000 stub.o -o stub.elf && llvm-objcopy -O binary stub.elf stub.bin
qemu-system-aarch64 -M raspi3b -kernel stub.bin -device loader,file=blob.bin,addr=$1,force-raw=on -display none -serial null -serial file:uart.txt -monitor none -d int,guest_errors,unimp -D q.log -S -gdb tcp::3333 & Q=$!
sleep 1
{ echo "set pagination off"; echo "set confirm off"; echo "set architecture aarch64"; echo "target remote :3333"; for a in $A; do echo "hbreak *$a"; done
cat <<'G'
continue
printf "PC %lx LR %lx\n", $pc, $lr
printf "MSG: "
x/s $x0
x/10gx $sp
info registers x0 x1 x2 x3 x19 x20 x21
set $f = $x29
set $i = 0
while $i < 16 && $f != 0
  printf "BT %lx\n", *(unsigned long*)($f+8)
  set $f = *(unsigned long*)$f
  set $i = $i + 1
end
detach
quit
G
} > g.gdb
timeout ${T:-40} gdb-multiarch -nx -batch -x g.gdb 2>&1 | grep -vE '^warning|^$|determine' | tee g.txt
kill $Q 2>/dev/null; wait $Q 2>/dev/null
echo "--- symbols"; grep -oE '(BT|LR|PC) [0-9a-f]+' g.txt | awk '{print $2}' | xargs python3 ../sym.py
