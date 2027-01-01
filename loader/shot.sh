L=$(python3 -c "import json;d=json.load(open('layout.json'));print(hex(d['load']),hex(d['entry']),hex(d['ba']))"); set -- $L
clang --target=aarch64-none-elf -DENTRY=$2 -DBOOTARGS=$3 -c stub.S -o stub.o && ld.lld -Ttext 0x80000 stub.o -o stub.elf && llvm-objcopy -O binary stub.elf stub.bin; rm -f fb.raw
(sleep ${T:-20}; echo 'pmemsave 0x34000000 4096000 "fb.raw"'; sleep 2; echo quit) | timeout 60 qemu-system-aarch64 -M raspi3b -kernel stub.bin -device loader,file=blob.bin,addr=$1,force-raw=on -display none -serial null -serial file:uart2.txt -monitor stdio >/dev/null 2>&1
python3 -c "
from PIL import Image
d=open('fb.raw','rb').read(); im=Image.frombuffer('RGBA',(800,1280),d,'raw','BGRA',0,1).convert('RGB'); print(len(im.getcolors(1<<20)),'colors'); im.save('/home/claude/giza/apple-kernel-screen.png')"
