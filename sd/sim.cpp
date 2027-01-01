#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <deque>
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8;
static u64 T_=0; static u64 now(){T_+=3;return T_;}
static int CASE; static FILE*CARD; static u32 nblk; static std::vector<u32> F(800*1280), M(16<<20>>2);
static u32 pm[0x1000],prd; static int pst; static int bad; static void viol(const char*m,u64 a,u32 v){ if(bad++<30) printf("VIOLATION %s %lx=%x\n",m,a,v); }
static u32 m[0x400]; static u32 mode_[40], gate=1, clkcfg=0x87878787;
static std::deque<u32> fifo; static u64 curlba; static u32 remain; static int state=0; static bool app=false; static int acmd=0; static u32 blocks_left; static int cmds[64]; static int glitch=0; static bool power(){ return (pm[0x504]&0x1000)&&(pm[0x506]&0x4000)&&(pm[0x52a]&0x10)&&(pm[0x52c]&0x80); }
static bool ready(){ if(CASE==1||!power()||gate) return false; for(int p=121;p<=126;p++) if(((mode_[p/5]>>(3*(p%5)))&7)!=1) return false; if((clkcfg>>8)&0x87) return false; return true; }
static void fill(){ while(remain&&fifo.size()<32){ static u32 sec[128]; static u64 have=~0ul; u32 off=(512*1-(remain%512?remain%512:512)); if(have!=curlba){ fseeko(CARD,(off_t)curlba*512,0); if(fread(sec,512,1,CARD)!=1) memset(sec,0,512); have=curlba; } fifo.push_back(sec[off/4]); remain-=4; if(remain%512==0) curlba++; } }
static void resp(u32 r){ m[0x40/4]=r; }
static void cmd(u32 raw){ u32 op=raw&63,arg=m[0x38/4]; bool isapp=app; app=false; cmds[op]++; if(raw&(1u<<13)) viol("WRITE BIT",op,raw); if(op==24||op==25||op==32||op==33||op==38||op==42||op==28||op==27||op==26||op==56) viol("WRITE COMMAND",op,raw);
  auto ok=[&]{ m[3]|=1u<<8; }; auto tmo=[&]{ m[3]|=1u<<9; };
  if(!ready()){ tmo(); return; } u32 clk=(m[0]>>20&3)?26000:((m[0]>>8)&0xfff)?26000/4/((m[0]>>8)&0xfff):13000; if(state<3&&clk>400) viol("identification clock too fast",op,clk);
  if(op==0){ state=0;acmd=0; ok(); return; }
  if(op==8){ if(CASE==4){tmo();return;} resp(0x1aa); ok(); return; }
  if(op==55){ app=true; resp(0x120); ok(); return; }
  if(op==41&&isapp){ acmd++; resp((acmd>5?0x80000000:0)|0xff8000|(acmd>5&&(arg>>30&1)&&CASE!=4?0x40000000:0)); state=1; m[3]|=1u<<10; return; }
  if(op==2){ m[0x4c/4]=0x03534453;m[0x48/4]=0x43333247;m[0x44/4]=0x80123456;m[0x40/4]=0x78013201; state=2; ok(); return; }
  if(op==3){ resp(0x12340500); state=3; ok(); return; }
  if(op==9){ if(CASE==4){ u32 mult=7,bl=9,cs=nblk/512-1; m[0x4c/4]=0x00260032; m[0x48/4]=0x5f590000|(bl<<16)|(cs>>2); m[0x44/4]=(cs&3)<<30|(mult<<15); } else { u32 c=nblk/1024-1; m[0x4c/4]=0x400e0032; m[0x48/4]=0x5b590000|(c>>16); m[0x44/4]=c<<16; } ok(); return; }
  if(op==7){ state=4; resp(0x700); ok(); return; }
  if(op==6&&isapp){ resp(0x920); ok(); return; }
  if(op==16||op==13||op==12){ if(op==12){remain=0;fifo.clear();} resp(0x900); ok(); return; }
  if(op==17||op==18){ if(state!=4) viol("read before select",op,0); if(((m[0x30/4]>>16)&3)!=1) viol("bus width",op,m[0x30/4]); u32 n=m[0x50/4]; if(((raw>>16)&0xfff)!=512) viol("blk len",op,raw); if((op==17)!=(((raw>>11)&3)==1)) viol("dtype",op,raw); curlba=CASE==4?arg/512:arg; remain=n*512; resp(0x900); ok(); if(CASE==3&&++glitch%5==0) m[3]|=1u<<15; if(CASE==5&&clk==26000) m[3]|=1u<<15; return; }
  viol("unknown command",op,arg); tmo(); }
struct Done{};
static u32 rd32(u64 a){ T_+=3; if(a>=0x98600000&&a<0x98600000+4096000) return F[(a-0x98600000)/4]; if(a>=0x50000000&&a<0x51000000) return M[(a-0x50000000)/4];
  if(a==0x1400702c) return 1; if(a==0x14007f40) return 0x98600000; if(a==0x14007044) return 3200; if(a>>12==0x14007||a==0x10007000) return 0;
  if(a==0x1000d0a4) return (1u<<21)|(pst?6u<<16|prd:0); if(a==0x10000070) return clkcfg; if(a==0x10005530) return CASE==1?2:0;
  if(a>=0x10005600&&a<0x10005900) return mode_[(a-0x10005600)>>4];
  if(a>>12==0x11240){ u32 o=a&0xfff; if(gate) return 0; if(o==0) return m[0]|0x80; if(o==8) return 0x1ff0000; if(o==0x14){ fill(); return fifo.size()*4; } if(o==0x1c){ fill(); if(fifo.empty()){viol("fifo underrun",a,0);return 0;} u32 v=fifo.front(); fifo.pop_front(); if(fifo.empty()&&!remain) m[3]|=1u<<12; return v; } if(o==0x3c) return 0; return m[o/4]; }
  viol("read",a,0); return 0; }
static void wr32(u64 a,u32 v){ T_+=3; if(a>=0x98600000&&a<0x98600000+4096000){F[(a-0x98600000)/4]=v;return;} if(a>=0x50000000&&a<0x51000000){M[(a-0x50000000)/4]=v;return;}
  if(a==0x10007000||a==0x10007008) return; if(a==0x10007014) throw Done(); if(a==0x1000d0a8){pst=0;return;}
  if(a==0x1000d0a0){ u32 r=((v>>16)&0x7fff)<<1; if(v>>31){ u32 k=r==0x504?0x1000:r==0x506?0x4000:r==0x52a?0x10:r==0x52c?0x80:0; if((pm[r]^v)&0xffff&~k) viol("pmic",r,v); pm[r]=v&0xffff; if(!power()) state=0; } else {prd=pm[r];pst=1;} return; }
  if(a==0x10000070){ if((clkcfg^v)&~0x8700u) viol("other clocks",a,v); clkcfg=v; return; } if(a==0x10000004){ if(v!=1u<<13) viol("clk upd",a,v); return; } if(a==0x1000108c){ if(v!=1u<<4) viol("gate",a,v); gate=0; return; }
  if(a>=0x10005600&&a<0x10005900){ int i=(a-0x10005600)>>4; for(int k=0;k<5;k++) if(((mode_[i]^v)>>(3*k))&7){int p=i*5+k; if(p<121||p>126) viol("pinmode",p,v);} mode_[i]=v; return; }
  if(a>=0x10005c70&&a<0x10005cb0) return;
  if(a>>12==0x11240){ u32 o=a&0xfff; if(gate){viol("reader used while off",a,v);return;} if(o==0xc){ m[3]&=~v; return; } if(o==0){ m[0]=v&~4u; return; } if(o==0x14){ if(v>>31) fifo.clear(); return; } m[o/4]=v; if(o==0x34) cmd(v); return; }
  viol("write",a,v); }
struct Reg{u64 a; operator u32()const{return rd32(a);} const Reg& operator=(u32 v)const{wr32(a,v);return *this;} const Reg& operator=(const Reg&o)const{wr32(a,rd32(o.a));return *this;} const Reg& operator|=(u32 v)const{wr32(a,rd32(a)|v);return *this;} const Reg& operator&=(u32 v)const{wr32(a,rd32(a)&v);return *this;}};
struct Dst{u64 a; Reg operator*()const{return Reg{a};} Dst operator++(int){Dst t=*this;a+=4;return t;} Dst&operator+=(u32 n){a+=4ul*n;return *this;}};
#include "body.inc"
int main(int c,char**v){ CASE=atoi(v[1]); CARD=fopen(v[2],"rb"); fseeko(CARD,0,2); nblk=ftello(CARD)/512; pm[0x100]=0x2023; pm[0x504]=0x1000;pm[0x506]=0x4000; pm[0x52a]=1;
 try{cmain(0);}catch(Done){} printf("case %d %s: t=%.1fs violations=%d cmd17=%d cmd18=%d cmd12=%d\n",CASE,v[2],T_/13e6,bad,cmds[17],cmds[18],cmds[12]); char n[32]; sprintf(n,"case%d.ppm",CASE); FILE*f=fopen(n,"wb"); fprintf(f,"P6 800 1280 255\n"); for(u32 p:F) fwrite(&p,3,1,f); fclose(f); }
