#!/bin/bash
# Fill big.hfs (already holds the iPadOS library cache). Local only, never committed.
set -e; cd /home/claude/giza; [ -d sys/m/root/bin ] || ./apfs-fuse/build/apfs-fuse -o allow_other sys/os.dmg sys/m; [ -d sys/m/root/bin ] || { echo "system image not mounted"; exit 1; }; R=$(echo ipsw/x-048-95747-019/Yuk*); M=sys/m/root; T=lhb/hfs/hfsplus; O=sys/big.hfs; cp --sparse=always sys/base.hfs $O; printf '/System\n/System/Library\n/System/Library/Caches\n/System/Library/Caches/com.apple.dyld\n' > /tmp/bdirs
mk(){ [ "$1" = / ] && return; grep -qxF "$1" /tmp/bdirs && return; mk "$(dirname "$1")"; $T $O mkdir "$1" >/dev/null; echo "$1" >> /tmp/bdirs; }
add(){ mk "$(dirname "$2")"; $T $O add "$1" "$2" >/dev/null; $T $O chmod ${3:-755} "$2" >/dev/null; }
for d in /bin /sbin /dev /private/etc /private/var/db /private/var/run /private/var/log /private/var/root/Library/Preferences /private/var/tmp /private/var/mobile/Library /private/tmp /private/app /System/Library/LaunchDaemons /usr/libexec; do mk $d; done
for l in etc var; do $T $O symlink /$l private/$l >/dev/null; done; $T $O symlink /tmp private/var/tmp >/dev/null
for f in /bin/cat /sbin/launchd /usr/libexec/xpcproxy /usr/lib/dyld /bin/expr /bin/ln /bin/mkdir /bin/mv /bin/rm /usr/bin/sed /sbin/mount; do add $R$f $f; done
add $M/bin/ps /bin/ps; add $M/bin/df /bin/df
add $R/private/etc/master.passwd /private/etc/master.passwd 600; add $R/private/etc/group /private/etc/group 644
add $R/System/Library/CoreServices/SystemVersion.plist /System/Library/CoreServices/SystemVersion.plist 644
( cd $M; find System/Library/Fonts/Core System/Library/Fonts/CoreUI System/Library/Fonts/CoreAddition System/Library/Fonts/AppFonts System/Library/Frameworks/CoreText.framework System/Library/Frameworks/CoreGraphics.framework System/Library/Frameworks/CoreFoundation.framework System/Library/PrivateFrameworks/FontServices.framework -type f ) > /tmp/bf 2>/dev/null || true
while read -r f; do add "$M/$f" "/$f" 644; done < /tmp/bf
for s in $SERVICES; do add $M/System/Library/LaunchDaemons/$s.plist /System/Library/LaunchDaemons/$s.plist 644; b=$(python3 -c "import plistlib,sys;p=plistlib.load(open(sys.argv[1],'rb'));print((p.get('ProgramArguments') or [p['Program']])[0])" $M/System/Library/LaunchDaemons/$s.plist); grep -qxF "$b" /tmp/badd 2>/dev/null || add "$M$b" "$b"; done
for x in $EXTRA; do ( cd $M; find $x -type f ) | while read -r f; do add "$M/$f" "/$f" 644; done; done
add /tmp/hello.txt /hello.txt 644; add cg/start /sbin/giza-start; add cg/init /usr/local/sbin/launchd.development; add var.tpl /giza-var.tpl 644; add cg/home /sbin/giza-home; add sb/rec /sbin/rec; add $R/System/Library/Filesystems/hfs.fs/Contents/Resources/mount_hfs /System/Library/Filesystems/hfs.fs/Contents/Resources/mount_hfs
for j in $JOBS; do lhb/hfs/hfsplus sys/big.hfs rm /System/Library/LaunchDaemons/$j.plist >/dev/null 2>&1 || true; add jobs-big/$j.plist /System/Library/LaunchDaemons/$j.plist 644; done
$T $O chmod 755 /System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64 > /dev/null
$T $O ls /sbin; echo "$(wc -l < /tmp/bf) resource files"
