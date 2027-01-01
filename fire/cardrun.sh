RAMD=../app.hfs bash build.sh "-DCARDROOT -DEMU -DGICD=0x08000000UL -DGICC=0x08010000UL" 2>&1 | grep -E 'error|limit' | cut -c1-60; cp Image.test emuImage; timeout ${TO:-250} python3 tapc.py $1
