/* Started by launchd from the card. Mounts the small app disk that ships in the boot image and runs the home screen from it. */
typedef const char*S; extern int printf(S,...); extern int posix_spawn(int*,S,void*const*,const void*,char*const*,char*const*); extern int waitpid(int,int*,int); extern int execv(S,char*const*); extern int access(S,int); extern unsigned sleep(unsigned);
int main(void){ int p=0,st=0; char*const env[]={"PATH=/usr/bin:/bin:/usr/sbin:/sbin",0}; char*const m[]={"mount_hfs","-o","rdonly","/dev/md1","/private/app",0};
    if(access("/private/app/giza-home",0)){ int e=posix_spawn(&p,"/System/Library/Filesystems/hfs.fs/Contents/Resources/mount_hfs",0,0,m,env); if(!e) waitpid(p,&st,0); printf("giza: app disk mount %d %d\n",e,st); }
    char*const a[]={"giza-home",0}; execv("/private/app/giza-home",a); execv("/sbin/giza-home",a); printf("giza: no home screen found\n"); sleep(5); return 1; }
