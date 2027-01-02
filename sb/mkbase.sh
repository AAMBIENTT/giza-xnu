#!/bin/bash
# build sys/base2.hfs from st/ plus the library cache
cd /home/claude/giza; T=lhb/hfs/hfsplus; rm -f sys/base2.hfs; truncate -s ${MB:-3350}M sys/base2.hfs; mkfs.hfsplus -v iPadOS sys/base2.hfs >/dev/null
for d in /System /System/Library /System/Library/Caches /System/Library/Caches/com.apple.dyld; do $T sys/base2.hfs mkdir $d >/dev/null; done; $T sys/base2.hfs add sys/cache /System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64 >/dev/null; $T sys/base2.hfs addall st / > /tmp/addall.txt 2>&1; fsck.hfsplus -fn sys/base2.hfs 2>&1 | tail -1
