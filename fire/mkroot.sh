#!/bin/bash
# Build a small HFS+ root from the user's own iPadOS ramdisk + our init. Output stays local; Apple's files are never committed.
set -e; cd /home/claude/giza/ipsw; R=$(echo x-048-95747-019/Yuk*); T=/home/claude/giza/lhb/hfs/hfsplus; O=/home/claude/giza/root.hfs; rm -f $O
(cd $R; sed -i "s#L=sorted(seen); print('  ',L)#open('/tmp/files','w').write('\\\\n'.join(sorted(seen)))#" /tmp/clo.py; python3 /tmp/clo.py /bin/cat)
truncate -s ${SZ:-11M} $O; mkfs.hfsplus -s -v giza $O >/dev/null
for d in /bin /sbin /dev /tmp /usr /usr/lib /usr/lib/system /private /private/var /private/etc /System /System/Library /System/Library/CoreServices; do $T $O mkdir $d >/dev/null; done
add(){ $T $O add "$1" "$2" >/dev/null; $T $O chmod 755 "$2" >/dev/null; }
while read -r f || [ -n "$f" ]; do add "$R$f" "$f"; done < /tmp/files
add $R/usr/lib/dyld /usr/lib/dyld; add ../init/launchd /sbin/launchd
add $R/System/Library/CoreServices/SystemVersion.plist /System/Library/CoreServices/SystemVersion.plist
printf '\n   This line was printed by Apple'"'"'s own /bin/cat\n   from iPadOS 13.1, running on an Amazon Fire HD 8.\n\n' > /tmp/hello.txt; add /tmp/hello.txt /hello.txt
fsck.hfsplus -fn $O 2>&1 | tail -3; $T $O ls / ; ls -l $O
