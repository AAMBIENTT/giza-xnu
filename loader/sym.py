import subprocess,sys,bisect
t=sorted((int(a[0],16),a[2]) for a in (l.split() for l in subprocess.run(['llvm-nm','/home/claude/giza/xnu.macho'],capture_output=True,text=True).stdout.splitlines()) if len(a)==3)
k=[x[0] for x in t]
def s(v):
    i=bisect.bisect_right(k,v)-1
    return '%s+%#x'%(t[i][1],v-t[i][0]) if i>=0 and v-t[i][0]<0x100000 else hex(v)
if __name__=='__main__':
    for a in sys.argv[1:]: print(a,s(int(a,16)))
