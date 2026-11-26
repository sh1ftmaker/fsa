/* GBA hardware: types, memory regions, IO registers (names as GBATEK / the AGB SDK). */
#ifndef GBA_H
#define GBA_H
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed char s8;
typedef signed short s16;
typedef signed int s32;
typedef volatile u8 vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;
typedef int bool32;

#define EWRAM       0x02000000
#define IWRAM       0x03000000
#define PLTT        0x05000000
#define BG_PLTT     0x05000000
#define OBJ_PLTT    0x05000200
#define VRAM        0x06000000
#define OBJ_VRAM    0x06010000
#define OAM         0x07000000
#define ROM         0x08000000

#define REG_ADDR(o) (0x04000000 + (o))
#define REG16(o)    (*(vu16 *)REG_ADDR(o))
#define REG32(o)    (*(vu32 *)REG_ADDR(o))

#define REG_DISPCNT   REG16(0x000)
#define REG_DISPSTAT  REG16(0x004)
#define REG_VCOUNT    REG16(0x006)
#define REG_BG0CNT    REG16(0x008)
#define REG_BG1CNT    REG16(0x00A)
#define REG_BG2CNT    REG16(0x00C)
#define REG_BG3CNT    REG16(0x00E)
#define REG_BG0HOFS   REG16(0x010)
#define REG_BG0VOFS   REG16(0x012)
#define REG_BG1HOFS   REG16(0x014)
#define REG_BG1VOFS   REG16(0x016)
#define REG_BG2HOFS   REG16(0x018)
#define REG_BG2VOFS   REG16(0x01A)
#define REG_BG3HOFS   REG16(0x01C)
#define REG_BG3VOFS   REG16(0x01E)
#define REG_WIN0H     REG16(0x040)
#define REG_WIN1H     REG16(0x042)
#define REG_WIN0V     REG16(0x044)
#define REG_WIN1V     REG16(0x046)
#define REG_WININ     REG16(0x048)
#define REG_WINOUT    REG16(0x04A)
#define REG_MOSAIC    REG16(0x04C)
#define REG_BLDCNT    REG16(0x050)
#define REG_BLDALPHA  REG16(0x052)
#define REG_BLDY      REG16(0x054)
#define REG_SOUNDCNT_L REG16(0x080)
#define REG_SOUNDCNT_H REG16(0x082)
#define REG_SOUNDCNT_X REG16(0x084)
#define REG_DMA0SAD   REG32(0x0B0)
#define REG_DMA0DAD   REG32(0x0B4)
#define REG_DMA0CNT   REG32(0x0B8)
#define REG_DMA1SAD   REG32(0x0BC)
#define REG_DMA1DAD   REG32(0x0C0)
#define REG_DMA1CNT   REG32(0x0C4)
#define REG_DMA2SAD   REG32(0x0C8)
#define REG_DMA2DAD   REG32(0x0CC)
#define REG_DMA2CNT   REG32(0x0D0)
#define REG_DMA3SAD   REG32(0x0D4)
#define REG_DMA3DAD   REG32(0x0D8)
#define REG_DMA3CNT   REG32(0x0DC)
#define REG_TM0CNT    REG32(0x100)
#define REG_TM1CNT    REG32(0x104)
#define REG_TM2CNT    REG32(0x108)
#define REG_TM3CNT    REG32(0x10C)
#define REG_KEYINPUT  REG16(0x130)
#define REG_KEYCNT    REG16(0x132)
#define REG_RCNT      REG16(0x134)
#define REG_JOYCNT    REG16(0x140)
#define REG_JOY_RECV  REG32(0x150)
#define REG_JOY_TRANS REG32(0x154)
#define REG_JOYSTAT   REG16(0x158)
#define REG_IE        REG16(0x200)
#define REG_IF        REG16(0x202)
#define REG_WAITCNT   REG16(0x204)
#define REG_IME       REG16(0x208)

/* JOYCNT / JOYSTAT bits */
#define JOYCNT_RESET  0x01
#define JOYCNT_RECV   0x02
#define JOYCNT_SEND   0x04
#define JOYCNT_IRQ    0x40
#define JOYSTAT_RECV  0x02
#define JOYSTAT_SEND  0x08
#define JOYSTAT_PSF0  0x10
#define JOYSTAT_PSF1  0x20

/* IE / IF bits */
#define INTR_VBLANK   0x0001
#define INTR_HBLANK   0x0002
#define INTR_VCOUNT   0x0004
#define INTR_SIO      0x0080
#define INTR_GAMEPAK  0x2000

/* DMA control (the high half of DMAxCNT) */
#define DMA_ENABLE    0x80000000
#define DMA_32BIT     0x04000000
#define DMA_SRC_FIX   0x01000000

/* AGB SDK system calls (svc wrappers in the original image) */
void CpuSet(const void *src, void *dst, u32 mode);
void CpuFastSet(const void *src, void *dst, u32 mode);
void LZ77UnCompVram(const void *src, void *dst);
void RegisterRamReset(u32 flags);
#define CPU_SET_16BIT  0x00000000
#define CPU_SET_32BIT  0x04000000
#define CPU_SET_FILL   0x01000000
void *memcpy(void *dst, const void *src, unsigned int n);
#endif
