// A tiny C API over libmgba for tools/harness.py (ctypes): load a multiboot image, run for
// a number of cycles, read/write the bus, and play the GameCube side of the JOY bus the
// way Dolphin's integrated mGBA does (GBASIOJOYSendCommand, a driver that claims JOY mode).
#include <mgba/flags.h>
#include <mgba/core/core.h>
#include <mgba/core/timing.h>
#include <mgba/core/log.h>
#include <mgba/gba/interface.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gba/sio.h>
#include <mgba/internal/arm/arm.h>
#include <mgba-util/vfs.h>
#include <mgba-util/memory.h>
#include <mgba-util/math.h>
#include <stdlib.h>
#include <string.h>

static struct mCore* core;
static struct GBASIODriver drv;
static int link_on;
static struct mTimingEvent ev;
static volatile int waiting;
static uint32_t* video;
static struct mLogger quiet;

static void quiet_log(struct mLogger* l, int cat, enum mLogLevel lvl, const char* fmt, va_list a) {
    (void)l; (void)cat; (void)lvl; (void)fmt; (void)a;
}
static void set_mode(struct GBASIODriver* d, enum GBASIOMode m) { (void)d; link_on = m == GBA_SIO_JOYBUS; }
static bool handles(struct GBASIODriver* d, enum GBASIOMode m) { (void)d; return m == GBA_SIO_JOYBUS; }
static bool d_init(struct GBASIODriver* d) { (void)d; return true; }
static void d_void(struct GBASIODriver* d) { (void)d; link_on = 0; }
static int devices(struct GBASIODriver* d) { (void)d; return 1; }
static void ev_cb(struct mTiming* t, void* c, uint32_t late) { (void)t; (void)c; (void)late; waiting = 0; }

int shim_init(const char* path) {
    link_on = 0;
    quiet.log = quiet_log;
    mLogSetDefaultLogger(&quiet);
    struct VFile* vf = VFileOpen(path, O_RDONLY);
    if (!vf) return -1;
    core = mCoreFindVF(vf);
    if (!core) return -2;
    core->init(core);
    mCoreInitConfig(core, NULL);
    mCoreConfigSetIntValue(&core->config, "useBios", 0);
    mCoreConfigSetIntValue(&core->config, "skipBios", 1);
    mCoreLoadConfig(core);
    unsigned w, h;
    core->baseVideoSize(core, &w, &h);
    video = calloc(w * h, 4);
    core->setVideoBuffer(core, (void*)video, w);
    if (!core->loadROM(core, vf)) return -3;
    memset(&drv, 0, sizeof drv);
    drv.init = d_init;
    drv.deinit = d_void;
    drv.reset = d_void;
    drv.setMode = set_mode;
    drv.handlesMode = handles;
    drv.connectedDevices = devices;
    GBASIOSetDriver(&((struct GBA*)core->board)->sio, &drv);
    core->reset(core);
    ev.context = NULL;
    ev.name = "harness";
    ev.callback = ev_cb;
    ev.priority = 0x80;
    return 0;
}

// run exactly `cycles` GBA cycles (16.78 MHz)
void shim_run(int cycles) {
    mTimingSchedule(core->timing, &ev, cycles);
    waiting = 1;
    while (waiting) core->runLoop(core);
}

uint64_t shim_cycles(void) { return mTimingGlobalTime(core->timing); }

// JOY command (0xFF reset, 0x00 status, 0x14 GBA->GC read, 0x15 GC->GBA write);
// data[0..4] in/out as GBASIOJOYSendCommand; returns the response length, -1 if JOY off
int shim_joy(int cmd, uint8_t* data) {
    if (!link_on) return -1;
    return GBASIOJOYSendCommand(&drv, (enum GBASIOJOYCommand)cmd, data);
}

void shim_read(uint32_t addr, uint8_t* out, int n) {
    for (int i = 0; i < n; i++) out[i] = core->rawRead8(core, addr + i, -1);
}
void shim_write(uint32_t addr, const uint8_t* in, int n) {
    for (int i = 0; i < n; i++) core->rawWrite8(core, addr + i, -1, in[i]);
}
// Give the cartridge space a ROM of `size` bytes (the C build's code lives there; EWRAM
// has no room the program never touches). Everything but [off, off + n) reads as mGBA's
// open bus without a cartridge (halfword at a = (a >> 1) & 0xFFFF), so the program's
// reads of the cartridge header see what they see without one.
int shim_rom(const uint8_t* data, int n, uint32_t off, uint32_t size) {
    struct GBA* gba = core->board;
    if (gba->memory.rom || off + n > size || size > GBA_SIZE_ROM0) return -1;
    // the full 32 MB, as mGBA's own copy-on-write ROM: GBAUnloadROM frees that size
    uint16_t* rom = anonymousMemoryMap(GBA_SIZE_ROM0);
    if (!rom) return -2;
    for (uint32_t a = 0; a < size; a += 2) rom[a >> 1] = (uint16_t)(((GBA_BASE_ROM0 + a) >> 1) & 0xFFFF);
    memcpy((uint8_t*)rom + off, data, n);
    gba->memory.rom = (uint32_t*)rom;
    gba->memory.romSize = size;
    gba->memory.romMask = toPow2(size) - 1;
    gba->isPristine = false;
    return 0;
}

uint32_t shim_reg(int r) { return ((struct ARMCore*)core->cpu)->gprs[r]; }
void shim_keys(uint32_t k) { core->setKeys(core, k); }
const uint32_t* shim_video(void) { return video; }
// IO registers as the CPU last wrote them (mGBA's io[] shadow), 0x400 bytes
void shim_io(uint8_t* out) { memcpy(out, ((struct GBA*)core->board)->memory.io, 0x400); }

void shim_deinit(void) {
    if (!core) return;
    mCoreConfigDeinit(&core->config);
    core->deinit(core);
    core = NULL;
    free(video); video = NULL;
}

// run `cycles` one instruction at a time, marking each executed halfword of
// [base, base + n*2) in `map` (coverage for harness.py --cover)
void shim_run_cover(int cycles, uint32_t base, uint8_t* map, int n) {
    struct ARMCore* cpu = core->cpu;
    uint64_t end = mTimingGlobalTime(core->timing) + cycles;
    while (mTimingGlobalTime(core->timing) < end) {
        int thumb = cpu->cpsr.t;
        uint32_t pc = cpu->gprs[ARM_PC] - (thumb ? 4 : 8);
        uint32_t i = (pc - base) >> 1;
        if (i < (uint32_t)n) map[i] = 1;
        core->step(core);
    }
}
