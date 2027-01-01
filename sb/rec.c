/* rec PROGRAM: run a program and keep everything it prints in tagged memory pages (testing in the emulator only) */
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long size_t; typedef long i64;
extern int pipe(int*); extern int fork(void); extern int dup2(int,int); extern int close(int); extern i64 read(int,void*,size_t); extern int execv(const char*,char*const*); extern int printf(const char*,...); extern void _exit(int); extern unsigned sleep(unsigned); extern int setsid(void);
struct pg { u32 magic, id, seq, len; u8 d[4080]; }; static struct pg pages[192] __attribute__((aligned(16384)));
int main(int ac,char**av){ int p[2]; if(pipe(p)) return 1; u32 id=0; for(const char*s=av[1];*s;s++) id=id*31+*s; if(!fork()){ setsid(); close(p[1]); for(u32 i=0;i<192;i++){ struct pg*g=&pages[i]; g->id=id; g->seq=i; g->magic=0x475a4c47; while(g->len<4080){ i64 n=read(p[0],g->d+g->len,4080-g->len); if(n<=0) for(;;) sleep(100); g->len+=n; } } for(;;){ static u8 b[4096]; if(read(p[0],b,4096)<=0) for(;;) sleep(100); } }
    close(p[0]); dup2(p[1],1); dup2(p[1],2); execv(av[1],av+1); printf("exec failed\n"); return 1; }
