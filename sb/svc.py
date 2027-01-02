# svc.py NAME... : which Apple job provides a mach service (or program), and its program
import plistlib,glob,sys
for f in glob.glob('/home/claude/giza/sys/m/root/System/Library/LaunchDaemons/*.plist'):
    try: p=plistlib.load(open(f,'rb'))
    except Exception: continue
    for n in sys.argv[1:]:
        if n in str(p): print(n,'<-',f.split('/')[-1][:-6],p.get('ProgramArguments') or p.get('Program'),p.get('UserName'))
