# names for standalone system programs: uses mdis.py's listing
import os,subprocess,bisect,glob,re
class P:
    def __init__(s,path):
        s.path=path; c='/tmp/'+path.split('/')[-1]
        if not os.path.exists(c+'.s'): subprocess.run(['cp',path,c]); subprocess.run(['python3','/home/claude/giza/mdis.py',c])
        s.f=[(int(l.split()[1],16),' '.join(l.split()[2:])) for l in open(c+'.s') if l.startswith('====')]; s.a=[x for x,_ in s.f]
    def name(s,v): i=bisect.bisect(s.a,v)-1; return '%x in %x %s'%(v,s.f[i][0],s.f[i][1])
def find(n):
    import glob
    for d in('usr/libexec','usr/sbin','usr/bin','sbin','System/Library/CoreServices/SpringBoard.app'):
        p='/home/claude/giza/sys/m/root/%s/%s'%(d,n)
        if os.path.isfile(p): return P(p)
        g=[x for x in glob.glob(p+'*') if len(n)>=15 and os.path.isfile(x)]
        if g: return P(g[0])
