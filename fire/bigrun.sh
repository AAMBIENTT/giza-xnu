# usage: bigrun.sh script ; CH = console height
RD=md0 bash build.sh "-DEMU -DGICD=0x08000000UL -DGICC=0x08010000UL -DDISKPG=$((2097152000/4096))" 2>&1 | tail -1 | cut -c1-40; cp Image.test emuImage; timeout ${TO:-250} python3 tapb.py $1
