# same image the bootloader would hand over: Image at 0x40080000, device tree pointer in x0
rm -f fb.raw; cat > bs.S <<'S'
.globl _start
_start: ldr x0,=0x48000000
 ldr x1,=0x40080000
 br x1
S
clang --target=aarch64-none-elf -c bs.S -o bs.o && ld.lld -Ttext 0x47000000 bs.o -o bs.elf 2>/dev/null
(sleep ${T:-25}; echo 'pmemsave 0x98600000 4096000 "fb.raw"'; echo 'pmemsave 0x44510000 16384 "plog.raw"'; echo 'info registers'; sleep 2; echo quit) | timeout 90 qemu-system-aarch64 -M virt,virtualization=on,gic-version=2 -cpu cortex-a53 -m 1536 -kernel bs.elf -device loader,file=Image.test,addr=0x40080000,force-raw=on $X -display none -serial null -monitor stdio -d int,guest_errors -D q.log > mon.txt 2>&1
python3 -c "
from PIL import Image
d=open('fb.raw','rb').read(); im=Image.frombuffer('RGBA',(800,1280),d,'raw','RGBA',0,1).convert('RGB'); print(len(im.getcolors(1<<20)),'colors'); im.save('fire.png')"
