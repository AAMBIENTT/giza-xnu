#!/bin/bash
# Build a small HFS+ root from the user's own iPadOS ramdisk. Output stays local; Apple's files are never committed.
#   LAUNCHD=apple  use Apple's launchd as pid 1 (default: our init).  PROGS = extra Apple programs.  SZ = image size.
set -e; cd /home/claude/giza/ipsw; R=$(echo x-048-95747-019/Yuk*); T=/home/claude/giza/lhb/hfs/hfsplus; O=/home/claude/giza/root.hfs; rm -f $O
python3 - $R /bin/cat $PROGS > /tmp/files <<'P'
import subprocess,sys,os
R=sys.argv[1]; seen=set()
def go(p):
    if p in seen: return
    if not os.path.exists(R+p): sys.stderr.write('missing %s\n'%p); return
    seen.add(p)
    o=subprocess.run(['llvm-objdump','--macho','--dylibs-used',R+p],capture_output=True,text=True).stdout
    for l in o.splitlines()[1:]:
        if ' (' in l: go(l.split(' (')[0].strip())
for t in sys.argv[2:]: go(t)
print('\n'.join(sorted(seen)))
P
truncate -s ${SZ:-12M} $O; mkfs.hfsplus -s -v giza $O >/dev/null
mk(){ [ "$1" = / ] && return; grep -qx "$1" /tmp/dirs 2>/dev/null && return; mk "$(dirname "$1")"; $T $O mkdir "$1" >/dev/null; echo "$1" >> /tmp/dirs; }
add(){ mk "$(dirname "$2")"; $T $O add "$1" "$2" >/dev/null; $T $O chmod ${3:-755} "$2" >/dev/null; }
: > /tmp/dirs; for d in /bin /sbin /dev /private/etc /private/var/db /private/var/run /private/var/log /private/var/root /private/var/tmp /private/tmp /System/Library/LaunchDaemons /usr/libexec; do mk $d; done
for l in etc var tmp; do $T $O symlink /$l private/$l >/dev/null; done
while read -r f; do add "$R$f" "$f"; done < /tmp/files
add $R/usr/lib/dyld /usr/lib/dyld; add $R/System/Library/CoreServices/SystemVersion.plist /System/Library/CoreServices/SystemVersion.plist 644
add $R/private/etc/master.passwd /private/etc/master.passwd 600; add $R/private/etc/group /private/etc/group 644
printf '\n   This line was printed by Apple'"'"'s own /bin/cat\n   from iPadOS 13.1, running on an Amazon Fire HD 8.\n\n' > /tmp/hello.txt; add /tmp/hello.txt /hello.txt 644
if [ "$LAUNCHD" = apple ]; then for f in ../jobs/*.plist; do add $f /System/Library/LaunchDaemons/$(basename $f) 644; done; add ../init/status /sbin/giza-status; else add ../init/launchd /sbin/launchd; fi
fsck.hfsplus -fn $O 2>&1 | tail -1; echo "$(wc -l < /tmp/files) Apple files, free: $($T $O ls / | tail -1)"
