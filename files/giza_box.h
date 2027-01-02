/* mailbox the loader leaves for the kernel (words) */
#define GBOX 0x44514000UL
enum { B_MAGIC, B_MODE, B_FB, B_PITCH, B_BEAT, B_MAXX, B_MAXY, B_TN=8, B_TXY=9, B_KEYS=10 /* test buttons */, B_CARD=32 /* 0 none, 1 card, 2 image in memory; then hc, blocks, rca, bytes lo, bytes hi, pieces, -, {start, count}... */ };
#define GBOX_MAGIC 0x545a4947u
