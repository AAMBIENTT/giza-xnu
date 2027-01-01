/* First program on the card. Makes /private/var writable (a disk in memory, empty at every start), then becomes Apple's launchd. */
typedef const char*S; typedef unsigned long size_t; extern int printf(S,...); extern int posix_spawn(int*,S,void*const*,const void*,char*const*,char*const*); extern int waitpid(int,int*,int); extern int execve(S,char*const*,char*const*); extern int open(S,int,...); extern int close(int); extern int dup2(int,int); extern int mkdir(S,unsigned short); extern int chmod(S,unsigned short); extern int chown(S,int,int); extern int chdir(S); extern int symlink(S,S); extern unsigned sleep(unsigned); extern int fflush(void*); extern int fcntl(int,int,...); extern int access(S,int);
#include "vardirs.h"
static char*const env[]={"PATH=/usr/bin:/bin:/usr/sbin:/sbin","CFLOG_FORCE_STDERR=1","OS_ACTIVITY_DT_MODE=1","__CFPREFERENCES_AVOID_DAEMON=1","__CF_USER_TEXT_ENCODING=0x0:0:0",0};
static int run(char*const*a){ int p=0,st=-1,e=posix_spawn(&p,a[0],0,0,a,env); if(e) return e|0x10000; waitpid(p,&st,0); return st; }
extern long read(int,void*,size_t), pwrite(int,const void*,size_t,long);
/* copy an empty, already formatted file system onto the memory disk: pairs of 4 KB blocks, position then contents */
static int fill(void){ static unsigned char b[8192] __attribute__((aligned(4096))); int f=open("/giza-var.tpl",0), d=open("/dev/rmd2",1), n=0; if(f<0||d<0) return 0x200; while(read(f,b,8192)==8192){ if(pwrite(d,b+4096,4096,*(long*)b)!=4096) return 0x300; n++; } close(f); close(d); return n?0:0x400; }
int main(int ac,char**av,char**envp){ int c=open("/dev/console",2); if(c>=0){ dup2(c,0); dup2(c,1); dup2(c,2); if(c>2) close(c); }
    if(!access("/dev/rmd2",0)){ int r=fill(); char*const m[]={"/System/Library/Filesystems/hfs.fs/Contents/Resources/mount_hfs","/dev/md2","/private/var",0}; int q=r?-1:run(m); int bad=0;
        if(!q&&!chdir("/private/var")){ for(unsigned i=0;i<sizeof D/sizeof*D;i++){ if(mkdir(D[i].p,0755)) bad++; if(chown(D[i].p,D[i].u,D[i].g)|chmod(D[i].p,D[i].m)) bad++; } chdir("/"); }
        { char*const k[]={"/sbin/rec","/usr/libexec/keybagd","--init",0}; if(!q&&!access(k[1],0)){ int x=run(k); printf("giza: keybagd --init %x\n",x); } } printf("giza: writable /var: format %x mount %x, %d problems\n",r,q,bad); } else printf("giza: no memory disk, /var stays read-only\n");
    fflush(0); for(int i=0;i<3;i++) close(i); char*a[]={"/sbin/launchd",0}; (void)ac; (void)av; execve("/sbin/launchd",a,envp); return 1; }
