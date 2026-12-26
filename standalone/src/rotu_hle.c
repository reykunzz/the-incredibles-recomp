#include <signal.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DOLRECOMP_CPU_HEADER "cpu/cpu.h"
#include "generated.h"

typedef int (*rotu_dvd_open_cb_t)(const char* path);
typedef int (*rotu_dvd_read_cb_t)(const char* path, void* dst, uint32_t len, uint32_t offset);

static rotu_dvd_open_cb_t g_dvd_open_cb = NULL;
static rotu_dvd_read_cb_t g_dvd_read_cb = NULL;
typedef void (*rotu_vi_retrace_cb_t)(void);
typedef void (*rotu_gx_copy_disp_cb_t)(uint32_t xfb_va, uint32_t clear_fb);
static rotu_vi_retrace_cb_t g_vi_retrace_cb = NULL;
static rotu_gx_copy_disp_cb_t g_gx_copy_disp_cb = NULL;

typedef void (*rotu_gx_fifo_cb_t)(uint32_t size, uint32_t value);
static rotu_gx_fifo_cb_t g_gx_fifo_cb = NULL;
void rotu_hle_set_gx_fifo_cb(rotu_gx_fifo_cb_t cb) {
    g_gx_fifo_cb = cb;
}

typedef void (*rotu_pad_cb_t)(uint16_t* buttons, int8_t* stick_x, int8_t* stick_y);
static rotu_pad_cb_t g_pad_cb = NULL;
void rotu_hle_set_pad_cb(rotu_pad_cb_t cb) {
    g_pad_cb = cb;
}

typedef void (*rotu_gx_state_cb_t)(uint32_t op, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3);
static rotu_gx_state_cb_t g_gx_state_cb = NULL;
static uint32_t gxd_proj = 0, gxd_mtx = 0, gxd_vp = 0, gxd_vdesc = 0, gxd_vfmt = 0;
static uint32_t gxd_begin = 0, gxd_texinit = 0, gxd_texload = 0, gxd_copydisp = 0;
static uint32_t xrs_hits = 0, xrs_last_lr = 0, xrs_last_r3 = 0, xrs_last_r4 = 0, xrs_last_r5 = 0;
static uint32_t g_hipl_tbl = 0, g_hipl_fn0 = 0, g_hipl_fn5 = 0, g_hipl_fn11 = 0;
static uint32_t g_ls_pkr = 0, g_ls_xst = 0, g_ls_qsa = 0, g_ls_zsl = 0;
static uint32_t g_pkr_ret_n = 0, g_pkr_ret[8];
static uint32_t g_pkr_log_n = 0, g_pkr_lr[4], g_pkr_r4[4], g_pkr_r5[4];
static uint32_t g_pkr_init = 0, g_pkr_step = 0, g_ifile_open = 0, g_boot_lr = 0;
static uint32_t g_hip_create = 0, g_hip_bfdread = 0, g_hip_status = 0, g_hip_toc = 0, g_hip_hipa = 0, g_hip_pack = 0;
static uint32_t g_cnt_fastopen = 0, g_cnt_open = 0, g_cnt_readabs = 0, g_cnt_readcb = 0;
static uint32_t g_tex_log_n = 0;
static uint32_t g_tex_img[6], g_tex_w[6], g_tex_h[6], g_tex_fmt[6];
static uint32_t g_wg_writes = 0;
static uint32_t g_wg_bytes = 0;
static uint32_t g_wg_cap_on = 0;
static uint32_t g_wg_cap_len = 0;
static uint8_t g_wg_cap[64];
static uint32_t g_wg_ev_n = 0;
static uint32_t g_wg_ev_sz[24];
static uint64_t g_wg_ev_val[24];
static uint32_t g_dvd_skip_cnt = 0;

static void rotu_external_write(CPUState* c, u32 addr, u64 value, u32 size) {
    (void)c;
    if (addr >= 0xCC008000u && addr < 0xCC009000u) {
        g_wg_writes++;
        g_wg_bytes += size;
        if (g_gx_fifo_cb && size > 0u && size <= 4u) g_gx_fifo_cb(size, (uint32_t)value);
        if (g_wg_cap_on && g_wg_ev_n < 24u) {
            g_wg_ev_sz[g_wg_ev_n] = size;
            g_wg_ev_val[g_wg_ev_n] = value;
            g_wg_ev_n++;
        }
        if (g_wg_cap_on && size > 0u && size <= 8u && g_wg_cap_len + size <= sizeof(g_wg_cap)) {
            for (u32 i = 0; i < size; i++) {
                g_wg_cap[g_wg_cap_len++] = (uint8_t)((value >> (8u * (size - 1u - i))) & 0xFFu);
            }
        }
    }
}


void rotu_hle_set_gx_state_cb(rotu_gx_state_cb_t cb) {
    g_gx_state_cb = cb;
}

void rotu_hle_set_vi_gx_callbacks(rotu_vi_retrace_cb_t vi_cb, rotu_gx_copy_disp_cb_t gx_cb) {
    g_vi_retrace_cb = vi_cb;
    g_gx_copy_disp_cb = gx_cb;
}
static uint32_t g_hipl_poll = 0, g_hipl_poll_ret = 0, g_pkr_memres = 0, g_pkr_find = 0;
static uint32_t g_pkr_step_ret = 0;
static uint32_t g_pkr_active = 0, g_pkr_cur_layer = 0, g_pkr_cur_read = 0, g_pkr_hits_end = 0;
static uint32_t g_samp_pc[16], g_samp_lr[16], g_samp_step[16], g_samp_n = 0;
static uint32_t g_last_layer_tag = 0, g_cur_read_pos = 0, g_cur_read_cnt = 0;
static uint32_t g_rb_cnt = 0, g_rb_h = 0, g_rb_dst = 0, g_rb_len = 0, g_rb_mode = 0, g_rb_async = 0, g_rb_ret = 0xDEADu, g_rb_blk = 0;
static uint32_t g_ra_fn = 0, g_ra_r4 = 0, g_ra_r5 = 0, g_ra_r6 = 0, g_ra_r7 = 0, g_ra_ret = 0xDEADu, g_ra_cnt = 0;
static uint32_t g_if_busy = 0, g_if_st[4], g_if_cb[4], g_if_f[4];
static uint32_t g_fsem_hits = 0;
static uint32_t g_fsem_last_lr = 0;
static uint32_t g_fsem_lrs[6] = {0};
static uint32_t g_rw_heap = 0x80800000u;

#define MAX_DVD_SLOTS 64
static char     g_dvd_paths[MAX_DVD_SLOTS][128];
static uint32_t g_dvd_sizes[MAX_DVD_SLOTS];
static int      g_dvd_next_slot = 1;
static uint32_t g_dvd_cb_ret_lr = 0u;
static int      g_dvd_cb_active = 0;

static int hle_dvd_find_or_open(const char* raw_path) {
    if (!g_dvd_open_cb || !raw_path || !raw_path[0]) return -1;
    char norm[128] = {0};
    if (raw_path[0] == '/') {
        snprintf(norm, sizeof(norm), "%s", raw_path);
    } else {
        snprintf(norm, sizeof(norm), "/%s", raw_path);
    }
    for (int i = 1; i < g_dvd_next_slot; i++) {
        if (strcmp(g_dvd_paths[i], norm) == 0) return i;
    }
    int sz = g_dvd_open_cb(norm);
    if (sz < 0 && raw_path[0] != '/') {
        sz = g_dvd_open_cb(raw_path);
        if (sz >= 0) snprintf(norm, sizeof(norm), "%s", raw_path);
    }
    if (sz < 0) return -1;
    if (g_dvd_next_slot >= MAX_DVD_SLOTS) g_dvd_next_slot = 1;
    int slot = g_dvd_next_slot++;
    snprintf(g_dvd_paths[slot], sizeof(g_dvd_paths[slot]), "%s", norm);
    g_dvd_sizes[slot] = (uint32_t)sz;
    return slot;
}

static inline void hle_wr32(uint8_t* ram, uint32_t va, uint32_t val) {
    uint32_t o = va & 0x01FFFFFFu;
    if (o + 4u > 0x01800000u) return;
    ram[o]   = (uint8_t)(val >> 24);
    ram[o+1] = (uint8_t)(val >> 16);
    ram[o+2] = (uint8_t)(val >> 8);
    ram[o+3] = (uint8_t)(val);
}

static inline uint32_t hle_rd32(const uint8_t* ram, uint32_t va) {
    uint32_t o = va & 0x01FFFFFFu;
    if (o + 4u > 0x01800000u) return 0u;
    return ((uint32_t)ram[o]<<24)|((uint32_t)ram[o+1]<<16)|((uint32_t)ram[o+2]<<8)|((uint32_t)ram[o+3]);
}

void rotu_hle_set_dvd_callbacks(rotu_dvd_open_cb_t open_cb, rotu_dvd_read_cb_t read_cb) {
    g_dvd_open_cb = open_cb;
    g_dvd_read_cb = read_cb;
}

static uint32_t hle_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |
           ((uint32_t)p[3]);
}

static void hle_log(char* buf, size_t cap, size_t* pos, const char* fmt, ...) {
    if (!buf || !pos || *pos + 1 >= cap) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf + *pos, cap - *pos, fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t adv = (size_t)n;
        if (*pos + adv >= cap) *pos = cap - 1;
        else *pos += adv;
    }
}

static int hle_load_dol(const uint8_t* dol, size_t sz, CPUState* cpu, uint32_t* out_entry) {
    if (!dol || sz < 0x100) return 0;
    // Clear BSS first because GC main.dol spans bss over .sdata (data6) and .sdata2 (data7)
    uint32_t bss_addr = hle_be32(dol + 0xD8);
    uint32_t bss_size = hle_be32(dol + 0xDC);
    if (bss_size && bss_addr >= 0x80000000u && (bss_addr - 0x80000000u) + bss_size <= cpu->ram_size) {
        memset(cpu->ram + (bss_addr - 0x80000000u), 0, bss_size);
    }
    for (int i = 0; i < 7; i++) {
        uint32_t off  = hle_be32(dol + 0x00 + i * 4);
        uint32_t addr = hle_be32(dol + 0x48 + i * 4);
        uint32_t len  = hle_be32(dol + 0x90 + i * 4);
        if (len && off + len <= sz && addr >= 0x80000000u && (addr - 0x80000000u) + len <= cpu->ram_size) {
            memcpy(cpu->ram + (addr - 0x80000000u), dol + off, len);
        }
    }
    for (int i = 0; i < 11; i++) {
        uint32_t off  = hle_be32(dol + 0x1C + i * 4);
        uint32_t addr = hle_be32(dol + 0x64 + i * 4);
        uint32_t len  = hle_be32(dol + 0xAC + i * 4);
        if (len && off + len <= sz && addr >= 0x80000000u && (addr - 0x80000000u) + len <= cpu->ram_size) {
            memcpy(cpu->ram + (addr - 0x80000000u), dol + off, len);
        }
    }
    if (out_entry) *out_entry = hle_be32(dol + 0xE0);
    return 1;
}

static int hle_apply_pre_hooks(CPUState* cpu) {
    switch (cpu->pc) {
    case 0x8022383Cu: // OSInit epilogue -> resume __start setelah bl OSInit
        cpu->pc = 0x800033A0u;
        return 1;
    case 0x802865DCu: { // MallocWrapper -> bump allocator di cpu.ram
        uint32_t sz = (cpu->gpr[3] + 31u) & ~31u;
        if (sz == 0) sz = 32u;
        if (g_rw_heap + sz < 0x81700000u) {
            cpu->gpr[3] = g_rw_heap;
            g_rw_heap += sz;
        } else {
            cpu->gpr[3] = 0u;
        }
        cpu->pc = cpu->lr;
        return 1;
    }
    case 0x80003100u: { // memset(dst, val, len) -> fast native memset + RAM clamp, returns dst
        uint32_t dst = cpu->gpr[3];
        uint8_t val = (uint8_t)(cpu->gpr[4] & 0xFFu);
        uint32_t n = cpu->gpr[5];
        if (dst >= 0x80000000u && (dst - 0x80000000u) < cpu->ram_size) {
            uint32_t off = dst - 0x80000000u;
            if (n > cpu->ram_size - off) n = cpu->ram_size - off;
            memset(cpu->ram + off, val, n);
        }
        cpu->pc = cpu->lr;
        return 1;
    }
    case 0x800031D8u: { // __fill_mem 1-byte tail loop: fill r5 bytes at r6+1 with (r7 & 0xFF)
        uint32_t n = cpu->gpr[5];
        uint32_t dst = cpu->gpr[6] + 1u;
        uint8_t val = (uint8_t)(cpu->gpr[7] & 0xFFu);
        if (n > 0u && dst >= 0x80000000u && (dst - 0x80000000u) < cpu->ram_size) {
            uint32_t off = dst - 0x80000000u;
            if (n > cpu->ram_size - off) n = cpu->ram_size - off;
            memset(cpu->ram + off, val, n);
        }
        cpu->gpr[6] = cpu->gpr[6] + cpu->gpr[5];
        cpu->gpr[5] = 0u;
        cpu->cr = (cpu->cr & 0x0FFFFFFFu) | 0x20000000u;
        cpu->pc = cpu->lr;
        return 1;
    }
    case 0x8000318Cu: { // __fill_mem mid-loop: fill r3 * 32 bytes at r4+4 with big-endian r7
        uint32_t iters = cpu->gpr[3];
        uint32_t r4 = cpu->gpr[4];
        uint32_t val = cpu->gpr[7];
        if (iters > 0u && iters <= (cpu->ram_size / 32u) + 1u) {
            uint32_t dst = r4 + 4u;
            uint32_t bytes = iters * 32u;
            if (dst >= 0x80000000u && (dst - 0x80000000u) < cpu->ram_size) {
                uint32_t off = dst - 0x80000000u;
                if (bytes > cpu->ram_size - off) bytes = cpu->ram_size - off;
                uint8_t b0 = (uint8_t)(val >> 24), b1 = (uint8_t)(val >> 16);
                uint8_t b2 = (uint8_t)(val >> 8), b3 = (uint8_t)(val);
                if (b0 == b1 && b1 == b2 && b2 == b3) {
                    memset(cpu->ram + off, b0, bytes);
                } else {
                    for (uint32_t i = 0; i + 3u < bytes; i += 4u) {
                        cpu->ram[off + i + 0u] = b0;
                        cpu->ram[off + i + 1u] = b1;
                        cpu->ram[off + i + 2u] = b2;
                        cpu->ram[off + i + 3u] = b3;
                    }
                }
            }
            cpu->gpr[4] = r4 + iters * 32u;
            cpu->gpr[3] = 0u;
            cpu->cr = (cpu->cr & 0x0FFFFFFFu) | 0x20000000u;
            cpu->pc = 0x800031B4u;
            return 1;
        }
        break;
    }
    case 0x80003130u: { // __fill_mem(dst, val, len) -> fast native memset + RAM clamp
        uint32_t dst = cpu->gpr[3];
        uint8_t val = (uint8_t)(cpu->gpr[4] & 0xFFu);
        uint32_t n = cpu->gpr[5];
        if (dst >= 0x80000000u && (dst - 0x80000000u) < cpu->ram_size) {
            uint32_t off = dst - 0x80000000u;
            if (n > cpu->ram_size - off) n = cpu->ram_size - off;
            memset(cpu->ram + off, val, n);
        }
        cpu->pc = cpu->lr;
        return 1;
    }
    case 0x800F818Cu: { // xMemorySetV32A32(dst, val, byte_size) -> fast native fill + RAM clamp
        uint32_t dst = cpu->gpr[3];
        uint32_t val = cpu->gpr[4];
        uint32_t words = cpu->gpr[5] >> 2;
        if (dst >= 0x80000000u && (dst - 0x80000000u) < cpu->ram_size) {
            uint32_t off = dst - 0x80000000u;
            uint32_t max_w = (cpu->ram_size - off) >> 2;
            if (words > max_w) words = max_w;
            uint8_t b0 = (uint8_t)(val >> 24), b1 = (uint8_t)(val >> 16), b2 = (uint8_t)(val >> 8), b3 = (uint8_t)val;
            for (uint32_t i = 0; i < words; i++) {
                uint8_t* w = cpu->ram + off + i * 4u;
                w[0] = b0; w[1] = b1; w[2] = b2; w[3] = b3;
            }
            cpu->gpr[3] = dst + words * 4u;
        }
        cpu->pc = cpu->lr;
        return 1;
    }
    case 0x800F8198u: { // xMemorySetV32A32 mid-loop yield -> finish remaining ctr words safely
        uint32_t dst = cpu->gpr[3];
        uint32_t val = cpu->gpr[4];
        uint32_t words = cpu->ctr;
        if (dst >= 0x80000000u && (dst - 0x80000000u) < cpu->ram_size) {
            uint32_t off = dst - 0x80000000u;
            uint32_t max_w = (cpu->ram_size - off) >> 2;
            if (words > max_w) words = max_w;
            uint8_t b0 = (uint8_t)(val >> 24), b1 = (uint8_t)(val >> 16), b2 = (uint8_t)(val >> 8), b3 = (uint8_t)val;
            for (uint32_t i = 0; i < words; i++) {
                uint8_t* w = cpu->ram + off + i * 4u;
                w[0] = b0; w[1] = b1; w[2] = b2; w[3] = b3;
            }
            cpu->gpr[3] = dst + words * 4u;
        }
        cpu->ctr = 0u;
        cpu->pc = cpu->lr;
        return 1;
    }
    case 0x8022A73Cu: // OSSleepThread -> skip only when _rwDlRasterShowRaster waits for GX/VI swap IRQ
        if (cpu->lr == 0x802955ACu) {
            cpu->pc = cpu->lr;
            return 1;
        }
        return 0;
    case 0x8023413Cu: // FSOUND_Init -> report success (1) for Phase 2 silent boot
        cpu->gpr[3] = 1u;
        cpu->pc = cpu->lr;
        return 1;
    case 0x802448E4u: { // FSOUND_Output_GC_MixThread -> mark ready flag and exit thread cleanly
        uint32_t flag_ea = cpu->gpr[13] + (uint32_t)(-6736);
        if (flag_ea >= 0x80000000u && (flag_ea - 0x80000000u) + 4u <= cpu->ram_size) {
            uint8_t* f = cpu->ram + (flag_ea - 0x80000000u);
            f[0] = 0; f[1] = 0; f[2] = 0; f[3] = 1;
        }
        cpu->pc = cpu->lr;
        return 1;
    }
    case 0x8024AFD8u: // FSOUND_Semaphore_Wait -> no-op + trace caller LR
        g_fsem_hits++;
        g_fsem_last_lr = cpu->lr;
        if (g_fsem_hits <= 6) g_fsem_lrs[g_fsem_hits - 1] = cpu->lr;
        cpu->pc = cpu->lr;
        return 1;
    case 0x8020B690u: // __AXOutInitDSP wait-for-callback flag -> advance to epilogue at 0x8020B69C
        cpu->pc = 0x8020B69Cu;
        return 1;
    case 0x80216AC4u: // DSPCheckMailFromDSP -> report mail ready (1)
        cpu->gpr[3] = 1u;
        cpu->pc = cpu->lr;
        return 1;
    case 0x8020F820u: // __AI_SRC_INIT final poll loop -> exit to epilogue at 0x8020F844
        cpu->pc = 0x8020F844u;
        return 1;
    case 0x8020F72Cu: // __AI_SRC_INIT 2nd sample-counter poll -> advance to 0x8020F738
        cpu->pc = 0x8020F738u;
        return 1;
    case 0x8020F6E8u: // __AI_SRC_INIT sample-counter poll -> advance 1 tick to 0x8020F6F4
        cpu->pc = 0x8020F6F4u;
        return 1;
    case 0x8020F674u: // __AI_SRC_INIT -> no-op (no AI hardware sample counter yet)
        cpu->pc = cpu->lr;
        return 1;
    case 0x8024B458u: // FSOUND_Time_Sleep -> no-op (single-threaded HLE has no OSAlarm wakeup)
        cpu->pc = cpu->lr;
        return 1;
    case 0x8028660Cu: // FreeWrapper (no-op untuk bump allocator)
        cpu->pc = cpu->lr;
        return 1;
    case 0x8020856Cu: // __ARChecksize -> skip polling ARAM hardware
        cpu->pc = cpu->lr;
        return 1;
    case 0x8020855Cu: // __ARGetInterruptStatus -> 0
        cpu->gpr[3] = 0u;
        cpu->pc = cpu->lr;
        return 1;
    case 0x802314C4u: // FMUSIC_StopAllSongs -> silent no-op
        cpu->pc = cpu->lr;
        return 1;
    case 0x80224E7Cu: // __OSCacheInit
        cpu->pc = cpu->lr;
        return 1;
    case 0x8020814Cu: // PPCMfhid0
        cpu->gpr[3] = 0x0011C464u;
        cpu->pc = cpu->lr;
        return 1;
    case 0x80223858u: // OSExceptionInit
    case 0x80224B4Cu: // DCInvalidateRange
    case 0x80224B78u: // DCFlushRange
    case 0x80224C04u: // ICInvalidateRange
    case 0x80224C5Cu: // LCDisable
    case 0x8022974Cu: // __OSInitSystemCall
    case 0x80227DBCu: // __OSInitMemoryProtection
        cpu->pc = cpu->lr;
        return 1;
    default:
        break;
    }
    if (cpu->pc >= 0x802248A4u && cpu->pc < 0x802249E0u) {
        // __OSInitAudioSystem -> return to OSInit + 4
        cpu->pc = 0x8022353Cu;
        return 1;
    }
    return 0;
}

static sigjmp_buf g_hle_jmp;
static volatile sig_atomic_t g_hle_in_cpu = 0;
static volatile int g_hle_sig = 0;
static volatile uint32_t g_hle_crash_step = 0;
static volatile uint32_t g_hle_crash_pc = 0;
static volatile uint32_t g_hle_crash_lr = 0;
static volatile uint32_t g_hle_crash_r3 = 0;
static volatile uint32_t g_hle_crash_r4 = 0;
static volatile uint32_t g_hle_crash_r5 = 0;
static void hle_sig_handler(int sig) {
    if (g_hle_in_cpu) {
        g_hle_sig = sig;
        g_hle_in_cpu = 0;
        siglongjmp(g_hle_jmp, 1);
    }
    _exit(128 + sig);
}
int rotu_hle_run_boot_mem(const uint8_t* dol, size_t dol_size, uint32_t max_steps, char* out_log, size_t out_cap) {
    if (max_steps < 30000000u) max_steps = 30000000u; else if (max_steps > 30000000u) max_steps = 30000000u;
    size_t pos = 0;
    if (out_log && out_cap > 0) out_log[0] = '\0';
    g_hipl_poll = 0; g_hipl_poll_ret = 0; g_pkr_memres = 0; g_pkr_find = 0; g_pkr_step_ret = 0;
    g_pkr_active = 0; g_pkr_cur_layer = 0; g_pkr_cur_read = 0; g_pkr_hits_end = 0; g_samp_n = 0;
    g_rb_cnt = 0; g_rb_ret = 0xDEADu;

    CPUState cpu;
    memset(&cpu, 0, sizeof(cpu));
    if (!cpu_init(&cpu)) {
        hle_log(out_log, out_cap, &pos, "[HLE] cpu_init failed\n");
        return -1;
    }
    cpu_reset(&cpu);
    hle_wr32(cpu.ram, 0x80000028u, 0x01800000u); // Physical MemSize = 24 MB
    hle_wr32(cpu.ram, 0x800000F0u, 0x01800000u); // Simulated MemSize = 24 MB
    hle_wr32(cpu.ram, 0x800000F8u, 162000000u);  // OS_BUS_CLOCK = 162 MHz
    hle_wr32(cpu.ram, 0x800000FCu, 486000000u);  // OS_CORE_CLOCK = 486 MHz

    uint32_t entry = 0;
    if (!hle_load_dol(dol, dol_size, &cpu, &entry)) {
        hle_log(out_log, out_cap, &pos, "[HLE] invalid DOL image\n");
        cpu_free(&cpu);
        return -2;
    }

    cpu.pc = entry;
    cpu.external_write = rotu_external_write;
    g_wg_writes = g_wg_bytes = g_wg_cap_on = g_wg_cap_len = g_wg_ev_n = g_dvd_skip_cnt = g_cnt_fastopen = g_cnt_open = g_cnt_readabs = g_cnt_readcb = g_tex_log_n = 0;
    cpu.gpr[1] = 0x817FF000u;
    cpu.msr |= 0x00002000u; // MSR_FP

    int os_traps = 0;
    int null_calls = 0;
    int hit_osinit = 0;
    int hit_dvdinit = 0;
    int hit_main = 0;
    uint32_t executed = 0;
    uint32_t last_pc = entry;

    static uint32_t pc_ring[32]; uint32_t pc_ridx = 0; uint32_t prev_r_pc = 0;
    uint32_t cnt_gx_init=0, cnt_gx_clear=0, cnt_gx_scis=0, cnt_gx_blend=0, cnt_gx_col=0, cnt_gx_alpha=0, cnt_gx_z=0, cnt_gx_tev=0, cnt_gx_dd=0, cnt_gx_sr=0;
    struct sigaction sa_new, sa_old_segv, sa_old_bus, sa_old_abrt;
    memset(&sa_new, 0, sizeof(sa_new));
    sa_new.sa_handler = hle_sig_handler;
    sigemptyset(&sa_new.sa_mask);
    sigaction(SIGSEGV, &sa_new, &sa_old_segv);
    sigaction(SIGBUS, &sa_new, &sa_old_bus);
    sigaction(SIGABRT, &sa_new, &sa_old_abrt);
    g_hle_sig = 0;
    if (sigsetjmp(g_hle_jmp, 1) == 0) {
        g_hle_in_cpu = 1;
    for (uint32_t step = 0; step < max_steps; step++) {
        if ((cpu.pc & 0xFFFF0000u) != 0 && cpu.pc != prev_r_pc) {
            if (cpu.pc < prev_r_pc || cpu.pc > prev_r_pc + 16u) {
                pc_ring[pc_ridx++ & 31u] = cpu.pc;
            }
            prev_r_pc = cpu.pc;
        }
        if (cpu.pc == 0x80223378u) hit_osinit = 1;
        if (cpu.pc == 0x802A28C0u) hit_dvdinit = 1;
        {
            static uint32_t seen_sdk = 0u;
            if (cpu.pc == 0x8020856Cu && !(seen_sdk & 1u)) { seen_sdk |= 1u; hle_log(out_log, out_cap, &pos, "[HLE] HIT __ARChecksize (step %u)\n", step); }
            if (cpu.pc == 0x8022F0C8u && !(seen_sdk & 2u)) { seen_sdk |= 2u; hle_log(out_log, out_cap, &pos, "[HLE] HIT VIInit (step %u)\n", step); }
            if (cpu.pc == 0x8022C47Cu && !(seen_sdk & 4u)) { seen_sdk |= 4u; hle_log(out_log, out_cap, &pos, "[HLE] HIT PADInit (step %u)\n", step); }
            if (cpu.pc == 0x80219A00u && !(seen_sdk & 8u)) { seen_sdk |= 8u; hle_log(out_log, out_cap, &pos, "[HLE] HIT GXInit (step %u)\n", step); }
            if (cpu.pc == 0x802A23F4u && !(seen_sdk & 16u)) { seen_sdk |= 16u; hle_log(out_log, out_cap, &pos, "[HLE] HIT DVDOpen (step %u)\n", step); }
            if (cpu.pc == 0x8007B498u || cpu.pc == 0x802A208Cu || cpu.pc == 0x802A23F4u) {
                static int dvd_logs = 0;
                if (dvd_logs < 10) {
                    uint32_t pa = cpu.gpr[3] & 0x01FFFFFFu;
                    const char* tag = (cpu.pc == 0x8007B498u) ? "iFileOpen" :
                                      (cpu.pc == 0x802A208Cu) ? "DVDConvertPath" : "DVDOpen";
                    char pbuf[64] = {0};
                    for (int k = 0; k < 63 && (pa + k) < 0x01800000u; k++) {
                        uint8_t c = cpu.ram[pa + k];
                        if (!c) break;
                        pbuf[k] = (c >= 32 && c < 127) ? (char)c : '?';
                    }
                    hle_log(out_log, out_cap, &pos, "[HLE] %s('%s') step=%u\n", tag, pbuf, step);
                    dvd_logs++;
                }
            }
            if (cpu.pc == 0x802A2380u && !(seen_sdk & 32u)) { seen_sdk |= 32u; hle_log(out_log, out_cap, &pos, "[HLE] HIT DVDFastOpen (step %u)\n", step); }
            if (cpu.pc == 0x8022F578u && !(seen_sdk & 64u)) { seen_sdk |= 64u; hle_log(out_log, out_cap, &pos, "[HLE] HIT VIWaitForRetrace (step %u)\n", step); }
            if (cpu.pc == 0x8021D110u && !(seen_sdk & 128u)) { seen_sdk |= 128u; hle_log(out_log, out_cap, &pos, "[HLE] HIT GXCopyDisp (step %u)\n", step); }
        }
        if (cpu.pc == 0x8004E118u) {
            static int allpad_cnt = 0;
            allpad_cnt++;
            if (allpad_cnt <= 5) {
                hle_log(out_log, out_cap, &pos, "[HLE] xPadUpdateAllPads #%d LR=0x%08X (step %u)\n", allpad_cnt, cpu.lr, step);
            }
            /* continue */
        }
        if (cpu.pc == 0x8022C5CCu) { static uint32_t pc_n=0; pc_n++; uint32_t b=cpu.gpr[3]-0x80000000u; if (b+48u<=0x01800000u) { memset(&cpu.ram[b],0,48); uint16_t btn=0; if ((pc_n>=1500u&&pc_n<=1530u)||(pc_n>=3000u&&pc_n<=3030u)) btn=0x1000u; else if ((pc_n>=2200u&&pc_n<=2230u)||(pc_n>=3500u&&pc_n<=3530u)) btn=0x0100u; int8_t sx=0, sy=0; if (g_pad_cb) { uint16_t lb=0; g_pad_cb(&lb,&sx,&sy); btn |= lb; } cpu.ram[b]=(uint8_t)(btn>>8); cpu.ram[b+1]=(uint8_t)(btn&0xFFu); cpu.ram[b+2]=(uint8_t)sx; cpu.ram[b+3]=(uint8_t)sy; cpu.ram[b+10]=0u; cpu.ram[b+22]=0xFFu; cpu.ram[b+34]=0xFFu; cpu.ram[b+46]=0xFFu; } if (pc_n==1u||pc_n==1500u||pc_n==2200u) hle_log(out_log,out_cap,&pos,"[HLE] PADRead #%u (step %u)\n",pc_n,step); cpu.gpr[3]=0u; cpu.pc=cpu.lr; continue; }
        if (cpu.pc == 0x80228760u) { cpu.gpr[3] = 0u; cpu.pc = cpu.lr; continue; } // OSGetResetButtonState -> FALSE
        if (cpu.pc == 0x801ED364u && step > 703000u) {
            static int div_logs = 0;
            if (div_logs < 5) {
                hle_log(out_log, out_cap, &pos, "[HLE] __div2i LR=0x%08X r3:r4=0x%08X%08X r5:r6=0x%08X%08X step=%u\n",
                        cpu.lr, cpu.gpr[3], cpu.gpr[4], cpu.gpr[5], cpu.gpr[6], step);
                div_logs++;
            }

        }
        if (cpu.pc == 0xDEAD0000u && g_dvd_cb_active) {
            g_dvd_cb_active = 0;
            cpu.gpr[3] = 1u; // DVDReadAsyncPrio returns TRUE
            cpu.pc = g_dvd_cb_ret_lr;
            continue;
        }
        if (cpu.pc == 0x800C8B5Cu) { // zMainMemCardSpaceQuery__Fv entry
            hle_log(out_log, out_cap, &pos, "[HLE] SKIP zMainMemCardSpaceQuery entry (step %u)\n", step);
            cpu.gpr[3] = 0u;
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x800C8BC4u) { // zMainMemCardSpaceQuery__Fv after bctrl -> full ABI unwind
            hle_log(out_log, out_cap, &pos, "[HLE] SKIP zMainMemCardSpaceQuery unwind @ 0x800C8BC4 (step %u)\n", step);
            uint32_t sp = cpu.gpr[1] & 0x01FFFFFFu;
            const uint8_t *m = cpu.ram;
            #define BE32(off) (((uint32_t)m[(off)]<<24)|((uint32_t)m[(off)+1]<<16)|((uint32_t)m[(off)+2]<<8)|(uint32_t)m[(off)+3])
            for (int r = 23; r <= 31; r++) {
                cpu.gpr[r] = BE32((sp + 0xDCu + (uint32_t)(r - 23) * 4u) & 0x01FFFFFFu);
            }
            cpu.lr = BE32((sp + 0x104u) & 0x01FFFFFFu);
            #undef BE32
            cpu.gpr[1] += 0x100u;
            cpu.gpr[3] = 0u;
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x802690D0u) { // RpWorldCreate circular/empty list loop guard
            static uint32_t rw_wc_spin = 0;
            if (++rw_wc_spin >= 16u || cpu.gpr[3] == 0u) {
                if (rw_wc_spin <= 18u) {
                    hle_log(out_log, out_cap, &pos, "[HLE] SKIP RpWorldCreate list loop @ 0x802690D0 -> 0x80269120 (r3=0x%08X step=%u)\n", cpu.gpr[3], step);
                }
                rw_wc_spin = 0;
                cpu.pc = 0x80269120u;
                continue;
            }
        }
        if (cpu.pc == 0x80269CD4u) { // WorldDeInitAtomicExt circular/null list loop guard
            static uint32_t rw_da_spin = 0;
            if (++rw_da_spin >= 16u || cpu.gpr[29] == 0u) {
                static int da_logged = 0; if (!da_logged) { da_logged = 1;
                    hle_log(out_log, out_cap, &pos, "[HLE] SKIP WorldDeInitAtomicExt list loop @ 0x80269CD4 -> 0x80269D44 (r29=0x%08X step=%u)\n", cpu.gpr[29], step);
                }
                rw_da_spin = 0;
                cpu.pc = 0x80269D44u;
                continue;
            }
        }
        if (cpu.pc == 0x8006D684u) { // xSpacePartitionTree2D::clear free-list wrap guard
            static uint32_t spt_spin = 0;
            if (++spt_spin >= 512u) {
                static int spt_logged = 0;
                if (!spt_logged) {
                    spt_logged = 1;
                    hle_log(out_log, out_cap, &pos, "[HLE] SKIP xSpacePartitionTree2D::clear wrap @ 0x8006D684 -> 0x8006D698 (r5=0x%08X r6=0x%08X step=%u)\n", cpu.gpr[5], cpu.gpr[6], step);
                }
                spt_spin = 0;
                cpu.pc = 0x8006D698u;
                continue;
            }
        }
        if (cpu.pc == 0x80208174u) { // PPCSync (sc; blr) -> no-op
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x8026A114u) { // RpWorldRemove* circular/null list loop guard
            static uint32_t rw_rc_spin = 0;
            if (++rw_rc_spin >= 16u) {
                static int rc_logged = 0;
                if (!rc_logged) {
                    rc_logged = 1;
                    hle_log(out_log, out_cap, &pos, "[HLE] SKIP 0x8026A114 list loop -> 0x8026A170 (step=%u)\n", step);
                }
                rw_rc_spin = 0;
                cpu.pc = 0x8026A170u;
                continue;
            }
        }
        if (cpu.pc == 0x8026AEC0u) { // RpWorldRemoveLight circular/null list loop guard
            static uint32_t rw_rl_spin = 0;
            if (++rw_rl_spin >= 16u || cpu.gpr[28] == 0u) {
                static int rl_logged = 0;
                if (!rl_logged) {
                    rl_logged = 1;
                    hle_log(out_log, out_cap, &pos, "[HLE] SKIP RpWorldRemoveLight list loop @ 0x8026AEC0 -> 0x8026AF1C (r28=0x%08X step=%u)\n", cpu.gpr[28], step);
                }
                rw_rl_spin = 0;
                cpu.pc = 0x8026AF1Cu;
                continue;
            }
        }
        if (cpu.pc == 0x80219A00u) { cnt_gx_init++; if (g_gx_state_cb) g_gx_state_cb(1u, 0, 0, 0, 0); cpu.pc = cpu.lr; continue; }
        else if (cpu.pc == 0x8021CE7Cu) {
            cnt_gx_clear++;
            uint32_t p = cpu.gpr[3] & 0x01FFFFFFu;
            const uint8_t *m = cpu.ram;
            uint32_t rgba = ((uint32_t)m[p]<<24)|((uint32_t)m[p+1]<<16)|((uint32_t)m[p+2]<<8)|(uint32_t)m[p+3];
            if (g_gx_state_cb) g_gx_state_cb(2u, rgba, cpu.gpr[4], 0, 0);
        }
        else if (cpu.pc == 0x802201D4u) { cnt_gx_scis++;  if (g_gx_state_cb) g_gx_state_cb(3u, cpu.gpr[3], cpu.gpr[4], cpu.gpr[5], cpu.gpr[6]); }
        else if (cpu.pc == 0x8021FA10u) { cnt_gx_blend++; if (g_gx_state_cb) g_gx_state_cb(4u, cpu.gpr[3], cpu.gpr[4], cpu.gpr[5], cpu.gpr[6]); }
        else if (cpu.pc == 0x8021FA64u) { cnt_gx_col++;   if (g_gx_state_cb) g_gx_state_cb(5u, cpu.gpr[3], 0, 0, 0); }
        else if (cpu.pc == 0x8021FA90u) { cnt_gx_alpha++; if (g_gx_state_cb) g_gx_state_cb(6u, cpu.gpr[3], 0, 0, 0); }
        else if (cpu.pc == 0x8021FABCu) { cnt_gx_z++;     if (g_gx_state_cb) g_gx_state_cb(7u, cpu.gpr[3], cpu.gpr[4], cpu.gpr[5], 0); }
        else if (cpu.pc == 0x8021F6B0u) { cnt_gx_tev++;   if (g_gx_state_cb) g_gx_state_cb(8u, cpu.gpr[3], 0, 0, 0); }
        else if (cpu.pc == 0x8021C198u) { cnt_gx_dd++;    if (g_gx_state_cb) g_gx_state_cb(9u, 0, 0, 0, 0); }
        if (cpu.pc == 0x8021FD80u) { gxd_proj++; if (g_gx_state_cb) g_gx_state_cb(13u, cpu.gpr[3], cpu.gpr[4], 0, 0); }
        else if (cpu.pc == 0x8021FEF8u) gxd_mtx++;
        else if (cpu.pc == 0x80220168u) gxd_vp++;
        else if (cpu.pc == 0x8021B184u) { gxd_vdesc++; if (g_gx_state_cb) g_gx_state_cb(12u, cpu.gpr[3], cpu.gpr[4], 0, 0); }
        else if (cpu.pc == 0x8021B608u) gxd_vfmt++;
        else if (cpu.pc == 0x8021C5E4u) { gxd_begin++; if (gxd_begin == 1u) g_wg_cap_on = 1u; if (g_gx_state_cb) g_gx_state_cb(11u, cpu.gpr[3], cpu.gpr[4], cpu.gpr[5], 0); }
        else if (cpu.pc == 0x8021DB00u) { gxd_texinit++;
            if (g_tex_log_n < 6u && cpu.gpr[4] >= 0x80000000u && cpu.gpr[4] != 0x80914B20u) { g_tex_img[g_tex_log_n] = cpu.gpr[4]; g_tex_w[g_tex_log_n] = cpu.gpr[5]; g_tex_h[g_tex_log_n] = cpu.gpr[6]; g_tex_fmt[g_tex_log_n] = cpu.gpr[7]; g_tex_log_n++; }
            if (g_gx_state_cb) g_gx_state_cb(14u, cpu.gpr[3], cpu.gpr[4], cpu.gpr[5], cpu.gpr[6]); }
        else if (cpu.pc == 0x802A2380u) g_cnt_fastopen++;
        else if (cpu.pc == 0x802A23F4u) g_cnt_open++;
        else if (cpu.pc == 0x802A44FCu) g_cnt_readabs++;
        else if (cpu.pc == 0x801F4914u) g_cnt_readcb++;
        else if (cpu.pc == 0x8003B138u) g_hip_create++;
        else if (cpu.pc == 0x8000AD28u) g_hip_bfdread++;
        else if (cpu.pc == 0x8000B1B4u) g_hip_status++;
        else if (cpu.pc == 0x80054748u) g_hip_toc++;
        else if (cpu.pc == 0x80055A54u) g_hip_hipa++;
        else if (cpu.pc == 0x80055A68u) g_hip_pack++;
        else if (cpu.pc == 0x8003B7F0u) {
            g_hipl_poll++;
            uint32_t h = cpu.gpr[3];
            if (h >= 0x80000000u && (h - 0x80000000u) + 28u <= cpu.ram_size) {
                hle_wr32(cpu.ram, h + 24u, 0xFFFFFFFFu);
                uint32_t bfd = hle_rd32(cpu.ram, h);
                if (bfd >= 0x80000000u && (bfd - 0x80000000u) + 76u <= cpu.ram_size) {
                    hle_wr32(cpu.ram, bfd + 72u, 0u);
                }
            }
            if (cpu.gpr[13] >= 0x80006000u && (cpu.gpr[13] - 0x80000000u) < cpu.ram_size) {
                hle_wr32(cpu.ram, cpu.gpr[13] - 20120u, 0u);
            }
            cpu.gpr[3] = 1u; // HIPL_READ_DONE
            g_hipl_poll_ret = 1u;
            cpu.pc = cpu.lr;
            continue;
        }
        else if (cpu.pc == 0x8003B898u) g_hipl_poll_ret = cpu.gpr[3];
        if (cpu.pc == 0x8003B8ACu) {
            g_rb_cnt++;
            g_rb_h = cpu.gpr[3]; g_rb_dst = cpu.gpr[4]; g_rb_len = cpu.gpr[5];
            if (g_rb_h >= 0x80000000u && (g_rb_h - 0x80000000u) + 36u <= cpu.ram_size) {
                g_rb_mode = hle_rd32(cpu.ram, g_rb_h + 8u);
                g_rb_async = hle_rd32(cpu.ram, g_rb_h + 20u);
                g_rb_blk = hle_rd32(cpu.ram, g_rb_h + 32u);
                uint32_t bfd = hle_rd32(cpu.ram, g_rb_h);
                g_ra_r4 = bfd;
                if (bfd >= 0x80000000u && (bfd - 0x80000000u) + 64u <= cpu.ram_size)
                    g_ra_fn = hle_rd32(cpu.ram, bfd + 60u);
            }
        }
        if (cpu.pc == 0x8003B8D8u) { g_rb_ret = cpu.gpr[3]; }
        if (cpu.pc == 0x8003B7A8u) {
            g_ra_cnt++;
            uint32_t h = cpu.gpr[3];
            g_ra_r4 = cpu.gpr[4]; g_ra_r5 = cpu.gpr[5]; g_ra_r6 = cpu.gpr[6]; g_ra_r7 = cpu.gpr[7];
            if (h >= 0x80000000u && (h - 0x80000000u) + 8u <= cpu.ram_size) {
                uint32_t bfd = hle_rd32(cpu.ram, h);
                if (bfd >= 0x80000000u && (bfd - 0x80000000u) + 64u <= cpu.ram_size)
                    g_ra_fn = hle_rd32(cpu.ram, bfd + 60u);
            }
        }
        if (cpu.pc == 0x80056CC8u) { // Fast native PKR_typeHdlr_idx(pr, typetag)
            uint32_t pr = cpu.gpr[3], want = cpu.gpr[4];
            uint32_t tbl = (pr >= 0x80000000u && (pr - 0x80000000u) + 4u <= cpu.ram_size)
                           ? hle_rd32(cpu.ram, pr) : 0u;
            int32_t found = -1;
            for (int32_t idx = 0; idx < 256 && tbl >= 0x80000000u && (tbl - 0x80000000u) + 4u <= cpu.ram_size; idx++, tbl += 40u) {
                uint32_t tag = hle_rd32(cpu.ram, tbl);
                if (tag == 0u) break;
                if (tag == want) { found = idx; break; }
            }
            cpu.gpr[3] = (uint32_t)found;
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x80056CD8u) { // Mid-loop fast native PKR_typeHdlr_idx
            uint32_t want = cpu.gpr[4], idx = cpu.gpr[5], tbl = cpu.gpr[6];
            uint32_t tag = cpu.gpr[0];
            int32_t found = -1;
            for (uint32_t guard = 0; guard < 256u; guard++) {
                if (tag == want) { found = (int32_t)idx; break; }
                idx++; tbl += 40u;
                if (tbl < 0x80000000u || (tbl - 0x80000000u) + 4u > cpu.ram_size) break;
                tag = hle_rd32(cpu.ram, tbl);
                if (tag == 0u) break;
            }
            cpu.gpr[3] = (uint32_t)found;
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x8007C304u) { cpu.gpr[3] = 0; cpu.pc = cpu.lr; continue; }
        if (cpu.pc == 0x80295C8Cu) { cpu.pc = 0x80295CA8u; continue; }
        if (cpu.pc == 0x8007AF0Cu) { static uint32_t s_e=0, s_en=0; uint32_t cur=cpu.gpr[28], env=cpu.gpr[30]; if (env!=s_e) { s_e=env; s_en=0; } if (cur<0x80000000u || cur>=0x81800000u || (++s_en>2048u)) { cpu.pc=0x8007B060u; continue; } }
        if (cpu.pc == 0x8025E0BCu) { static uint32_t s_c=0, s_n=0; uint32_t cur=cpu.gpr[6], cl=cpu.gpr[27]; if (cl!=s_c) { s_c=cl; s_n=0; } if (cur<0x80000000u || cur>=0x81800000u || (++s_n>2048u)) { cpu.gpr[3]=cl; cpu.pc=0x8025E0F4u; continue; } }
        if (cpu.pc == 0x8003F6E0u) { // Guard xJSPNodeLightBuild linked-list loop against NULL/cycle
            static uint32_t jsp_spins = 0;
            uint32_t node = cpu.gpr[8];
            if (node < 0x80000000u || (node - 0x80000000u) + 8u > cpu.ram_size || (++jsp_spins > 4096u)) {
                jsp_spins = 0u;
                cpu.pc = 0x8003F734u;
                continue;
            }
        }
        if (cpu.pc == 0x8008A988u) { // iTimeGet() -> monotonic 64-bit OSTime (r3=hi, r4=lo)
            static uint64_t g_sim_tb = 0;
            g_sim_tb += 100000ULL; // ~2.5ms @ 40.5MHz
            cpu.gpr[3] = (uint32_t)(g_sim_tb >> 32);
            cpu.gpr[4] = (uint32_t)(g_sim_tb & 0xFFFFFFFFu);
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x80287C40u) { // Guard RwFrameRemoveChild walk against NULL/cycle
            static uint32_t rwrm_spins = 0;
            uint32_t node = cpu.gpr[0];
            uint32_t next = (node >= 0x80000000u && (node - 0x80000000u) + 160u <= cpu.ram_size)
                            ? hle_rd32(cpu.ram, node + 156u) : 0u;
            if (node == 0u || next == 0u || next == node || (++rwrm_spins > 1024u)) {
                rwrm_spins = 0u;
                cpu.gpr[3] = cpu.gpr[31];
                cpu.pc = 0x80287CDCu;
                continue;
            }
        }
        if (cpu.pc == 0x800C8B04u) { // Skip zMainFirstScreen splash countdown -> continue to BOOT.HIP!
            cpu.pc = 0x800C8B30u;
            continue;
        }
        if (cpu.pc == 0x8007B808u) {
            uint32_t r13 = cpu.gpr[13];
            if (r13 >= 0x80005000u && (r13 - 0x80000000u) < cpu.ram_size)
                g_if_busy = hle_rd32(cpu.ram, r13 - 17580u);
            for (int k = 0; k < 4; k++) {
                uint32_t sa = 0x80368F28u + (uint32_t)(k * 28);
                g_if_f[k]  = hle_rd32(cpu.ram, sa + 0u);
                g_if_st[k] = hle_rd32(cpu.ram, sa + 16u);
                g_if_cb[k] = hle_rd32(cpu.ram, sa + 20u);
                if (g_if_cb[k] != 0u && g_if_st[k] == 1u) {
                    hle_wr32(cpu.ram, sa + 16u, 2u); // DONE -> let iFileAsyncService run real cb & free slot
                    g_if_st[k] = 2u;
                }
            }
        }
        if (cpu.pc == 0x8003B7D4u) { g_ra_cnt++; g_ra_ret = cpu.gpr[3]; }
        if (cpu.pc == 0x80054258u) { g_pkr_step_ret = cpu.gpr[3]; }
        if (cpu.pc == 0x80054248u) {
            uint32_t r13 = cpu.gpr[13];
            if (r13 >= 0x80005000u && (r13 - 0x80000000u) < cpu.ram_size) {
                g_pkr_active = cpu.ram[(r13 - 18592u) - 0x80000000u];
                g_pkr_cur_layer = hle_rd32(cpu.ram, r13 - 18588u);
                g_pkr_cur_read  = hle_rd32(cpu.ram, r13 - 18596u);
            }
            g_pkr_hits_end++;
        }
        if ((step > 0 && (step % 4000000u) == 0 && g_samp_n < 16u)) {
            g_samp_step[g_samp_n] = (uint32_t)step;
            g_samp_pc[g_samp_n] = cpu.pc;
            g_samp_lr[g_samp_n] = cpu.lr;
            g_samp_n++;
        }
        else if (cpu.pc == 0x80054B34u) g_pkr_memres++;
        else if (cpu.pc == 0x80054DA4u) g_pkr_find++;
        else if (cpu.pc == 0x800EB82Cu) g_pkr_step_ret = cpu.gpr[3];
        else if (cpu.pc == 0x80054268u) { g_pkr_init++;
            if (g_hipl_tbl == 0u) {
                g_hipl_tbl = hle_rd32(cpu.ram, (cpu.gpr[13] - 18624u) & 0x01FFFFFFu);
                if (g_hipl_tbl >= 0x80000000u && g_hipl_tbl < 0x81800000u) {
                    uint32_t tp = g_hipl_tbl & 0x01FFFFFFu;
                    g_hipl_fn0 = hle_rd32(cpu.ram, tp + 0u);
                    g_hipl_fn5 = hle_rd32(cpu.ram, tp + 20u);
                    g_hipl_fn11 = hle_rd32(cpu.ram, tp + 44u);
                }
            }
            if (g_pkr_log_n < 4u) { g_pkr_lr[g_pkr_log_n] = cpu.lr; g_pkr_r4[g_pkr_log_n] = cpu.gpr[4]; g_pkr_r5[g_pkr_log_n] = cpu.gpr[5]; g_pkr_log_n++; } }
        else if (cpu.pc == 0x800548BCu) g_pkr_step++;
        else if (cpu.pc == 0x8007B498u) g_ifile_open++;
        else if (cpu.pc == 0x80071A68u) { if (g_pkr_ret_n < 8u) g_pkr_ret[g_pkr_ret_n++] = cpu.gpr[3]; }
        else if (cpu.pc == 0x80054248u) g_ls_pkr++;
        else if (cpu.pc == 0x8007139Cu) g_ls_xst++;
        else if (cpu.pc == 0x8007123Cu) g_ls_qsa++;
        else if (cpu.pc == 0x800E85B4u) g_ls_zsl++;
        else if (cpu.pc == 0x8021E108u) gxd_texload++;
        else if (cpu.pc == 0x8021D110u) gxd_copydisp++;
        else if (cpu.pc == 0x80058F18u) {
            xrs_hits++;
            xrs_last_lr = cpu.lr;
            xrs_last_r3 = cpu.gpr[3];
            xrs_last_r4 = cpu.gpr[4];
            xrs_last_r5 = cpu.gpr[5];
        }

        if (cpu.pc == 0x80285F50u) { // RwCameraShowRaster -> frame swap
            cnt_gx_sr++;
            if (g_gx_state_cb) g_gx_state_cb(10u, 0, 0, 0, 0);
            static uint32_t rw_sr = 0;
            if (++rw_sr <= 5u) {
                hle_log(out_log, out_cap, &pos, "[HLE] HIT RwCameraShowRaster #%u (step %u)\n", rw_sr, step);
            }
        }
        if (cpu.pc == 0x8021C198u) { // GXDrawDone entry -> instant GPU done!
            static uint32_t gx_dd = 0;
            if (++gx_dd <= 5u) {
                hle_log(out_log, out_cap, &pos, "[HLE] HIT GXDrawDone #%u (step %u)\n", gx_dd, step);
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x8021C1CCu) { // GXDrawDone mid-call -> instant GPU done unwind
            static uint32_t gx_ddm = 0;
            if (++gx_ddm <= 5u) {
                hle_log(out_log, out_cap, &pos, "[HLE] SKIP GXDrawDone wait @ 0x8021C1CC #%u (step %u)\n", gx_ddm, step);
            }
            if (0u > 0u) {
                uint32_t sp = cpu.gpr[1] & 0x01FFFFFFu;
                const uint8_t *m = cpu.ram;
                uint32_t lr_off = (sp + 0u + 4u) & 0x01FFFFFFu;
                cpu.lr = ((uint32_t)m[lr_off]<<24)|((uint32_t)m[lr_off+1]<<16)|((uint32_t)m[lr_off+2]<<8)|(uint32_t)m[lr_off+3];
                cpu.gpr[1] += 0u;
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x80229D74u) { // SelectThread idle -> dump call stack & stop cleanly
            uint32_t sp = cpu.gpr[1] & 0x01FFFFFFu;
            const uint8_t *m = cpu.ram;
            #define BE32(off) (((uint32_t)m[(off)]<<24)|((uint32_t)m[(off)+1]<<16)|((uint32_t)m[(off)+2]<<8)|(uint32_t)m[(off)+3])
            for (uint32_t i = 0; i < 20; i++) {
                uint32_t idx = (pc_ridx - 20u + i) & 31u;
                hle_log(out_log, out_cap, &pos, "[HLE]   pc[-%u]=0x%08X\n", 20u - i, pc_ring[idx]);
            }
            hle_log(out_log, out_cap, &pos, "[HLE] SLEEP @ SelectThread(0x80229D74) step=%u lr=0x%08X r30=0x%08X r31=0x%08X sp=0x%08X\n",
                    step, cpu.lr, cpu.gpr[30], cpu.gpr[31], cpu.gpr[1]);
            for (uint32_t i = 0; i < 6 && sp > 0 && sp < 0x017FF000u; i++) {
                uint32_t back = BE32(sp);
                uint32_t ret = (back > 0 && back < 0x017FF000u) ? BE32((back + 4u) & 0x01FFFFFFu) : 0u;
                hle_log(out_log, out_cap, &pos, "[HLE]   bt[%u] sp=0x%08X back=0x%08X ret=0x%08X\n", i, 0x80000000u | sp, back, ret);
                if (back < 0x80000000u || back >= 0x81800000u) break;
                sp = back & 0x01FFFFFFu;
            }
            #undef BE32
            break;
        }
        if (cpu.pc == 0x8028BC74u) { // _rwFrameSyncDirty entry -> no-op
            static int fsd_cnt = 0;
            if (++fsd_cnt <= 3) {
                hle_log(out_log, out_cap, &pos, "[HLE] SKIP _rwFrameSyncDirty #%d (step %u)\n", fsd_cnt, step);
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc >= 0x8028BC98u && cpu.pc <= 0x8028BCA8u) { // exit _rwFrameSyncDirty loop
            cpu.pc = 0x8028BCACu;
            continue;
        }
        if (cpu.pc == 0x8028BB28u) { // FrameSyncHierarchy -> skip NULL loop sementara
            static int fs_cnt = 0;
            if (++fs_cnt <= 3) {
                hle_log(out_log, out_cap, &pos, "[HLE] SKIP FrameSyncHierarchy #%d (step %u)\n", fs_cnt, step);
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x802865DCu) { // MallocWrapper di loop luar
            static int rw_m_cnt = 0;
            uint32_t raw_sz = (cpu.gpr[3] >= 0x80000000u) ? cpu.gpr[4] : cpu.gpr[3];
            uint32_t sz = (raw_sz + 31u) & ~31u;
            if (sz == 0) sz = 32u;
            uint32_t alloc_out = 0u;
            if (sz > 0x00800000u) sz = 64u * 1024u;
            if (g_rw_heap + sz < 0x81700000u) {
                alloc_out = g_rw_heap;
                uint32_t phys = alloc_out & 0x01FFFFFFu;
                if (phys + sz <= 0x01800000u) memset(cpu.ram + phys, 0, sz);
                g_rw_heap += sz;
            }
            if (++rw_m_cnt <= 5) {
                hle_log(out_log, out_cap, &pos, "[HLE] MallocWrapper #%d r3=0x%08X r4=%u r5=%u -> 0x%08X\n",
                        rw_m_cnt, cpu.gpr[3], cpu.gpr[4], cpu.gpr[5], alloc_out);
            }
            cpu.gpr[3] = alloc_out;
            /* logged */
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x8028660Cu) { // FreeWrapper di loop luar
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x80287254u) { // Setelah bl _rwDeviceRegisterPlugin
            hle_log(out_log, out_cap, &pos, "[HLE] _rwDeviceRegisterPlugin returned r3=0x%08X (step %u)\n", cpu.gpr[3], step);
        }
        if (cpu.pc == 0x802801A0u) {
            hle_log(out_log, out_cap, &pos, "[HLE] HIT _rwMemoryClose LR=0x%08X (step %u)\n", cpu.lr, step);
        }
        if (cpu.pc >= 0x80220000u && cpu.pc <= 0x80285000u && step >= 795430u && step <= 795555u) {
            static uint32_t last_dbg_lr = 0u;
            if (cpu.lr != last_dbg_lr) {
                last_dbg_lr = cpu.lr;
                hle_log(out_log, out_cap, &pos, "[HLE] dbg pc=0x%08X lr=0x%08X r3=0x%08X (step %u)\n", cpu.pc, cpu.lr, cpu.gpr[3], step);
            }
        }
        if (cpu.pc == 0x8007B66Cu) { // iFileRead selesai sinkron -> clear g_iFileReadPending
            hle_wr32(cpu.ram, cpu.gpr[13] - 0x44ACu, 0u);
        }
        if (cpu.pc == 0x802A208Cu && g_dvd_open_cb) { // DVDConvertPathToEntrynum
            if (g_boot_lr == 0u && step > 822000u && step < 824000u) g_boot_lr = cpu.lr;
            uint32_t pa = cpu.gpr[3] & 0x01FFFFFFu;
            char pbuf[128] = {0};
            for (int k = 0; k < 127 && (pa + k) < 0x01800000u; k++) {
                uint8_t c = cpu.ram[pa + k];
                if (!c) break;
                pbuf[k] = (char)c;
            }
            int slot = hle_dvd_find_or_open(pbuf);
            hle_log(out_log, out_cap, &pos, "[HLE] DVDConvertPath('%s') -> entry=%d sz=%u\n",
                    pbuf, slot, (slot > 0) ? g_dvd_sizes[slot] : 0u);
            cpu.gpr[3] = (slot > 0) ? (uint32_t)slot : 0xFFFFFFFFu;
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x802A2380u && g_dvd_open_cb) { // DVDFastOpen
            int slot = (int)cpu.gpr[3];
            uint32_t fi = cpu.gpr[4];
            if (slot > 0 && slot < g_dvd_next_slot) {
                hle_wr32(cpu.ram, fi + 0x0Cu, 0u); // DVD_STATE_END
                hle_wr32(cpu.ram, fi + 0x30u, (uint32_t)slot);
                hle_wr32(cpu.ram, fi + 0x34u, g_dvd_sizes[slot]);
                cpu.gpr[3] = 1u;
            } else {
                cpu.gpr[3] = 0u;
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x802A23F4u && g_dvd_open_cb) { // DVDOpen
            uint32_t pa = cpu.gpr[3] & 0x01FFFFFFu;
            uint32_t fi = cpu.gpr[4];
            char pbuf[128] = {0};
            for (int k = 0; k < 127 && (pa + k) < 0x01800000u; k++) {
                uint8_t c = cpu.ram[pa + k];
                if (!c) break;
                pbuf[k] = (char)c;
            }
            int slot = hle_dvd_find_or_open(pbuf);
            hle_log(out_log, out_cap, &pos, "[HLE] DVDOpen('%s') -> entry=%d sz=%u\n",
                    pbuf, slot, (slot > 0) ? g_dvd_sizes[slot] : 0u);
            if (slot > 0) {
                hle_wr32(cpu.ram, fi + 0x0Cu, 0u);
                hle_wr32(cpu.ram, fi + 0x30u, (uint32_t)slot);
                hle_wr32(cpu.ram, fi + 0x34u, g_dvd_sizes[slot]);
                cpu.gpr[3] = 1u;
            } else {
                cpu.gpr[3] = 0u;
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x802A2704u && g_dvd_read_cb) { // DVDReadAsyncPrio
            uint32_t fi = cpu.gpr[3];
            uint32_t dst = cpu.gpr[4] & 0x01FFFFFFu;
            uint32_t len = cpu.gpr[5];
            uint32_t off = cpu.gpr[6];
            int slot = (int)hle_rd32(cpu.ram, fi + 0x30u);
            int got = -1;
            if (slot > 0 && slot < g_dvd_next_slot && dst + len <= 0x01800000u) {
                got = g_dvd_read_cb(g_dvd_paths[slot], cpu.ram + dst, len, off);
                static int s_drlog=0; if (s_drlog++ < 80) hle_log(out_log, out_cap, &pos, "[HLE] DVDRead('%s', len=%u, off=%u) -> %d\n",
                        g_dvd_paths[slot], len, off, got);
            }
            if (got < 0 && g_dvd_skip_cnt < 8u) {
                g_dvd_skip_cnt++;
                hle_log(out_log, out_cap, &pos, "[HLE] DVDRead SKIP slot=%d dst=0x%08X len=%u off=%u\n", slot, dst, len, off);
            }
            uint32_t cb = cpu.gpr[7];
            hle_wr32(cpu.ram, fi + 0x0Cu, 0u); // cb.state = DVD_STATE_END
            hle_wr32(cpu.ram, fi + 0x1Cu, len); // cb.length
            hle_wr32(cpu.ram, fi + 0x20u, (got >= 0) ? (uint32_t)got : 0u); // cb.transferredSize
            if (cb != 0u && got >= 0 && !g_dvd_cb_active) {
                g_dvd_cb_active = 1;
                g_dvd_cb_ret_lr = cpu.lr;
                cpu.gpr[3] = (uint32_t)got;
                cpu.gpr[4] = fi;
                cpu.lr = 0xDEAD0000u;
                cpu.pc = cb;
                continue;
            }
            cpu.gpr[3] = (got >= 0) ? 1u : 0u;
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x802A24BCu) { cpu.gpr[3] = 1u; cpu.pc = cpu.lr; continue; } // DVDClose
        if (cpu.pc == 0x802A4A18u || cpu.pc == 0x802A4A64u) { cpu.gpr[3] = 0u; cpu.pc = cpu.lr; continue; } // DVDGet*Status
        if (cpu.pc == 0x8021D110u) { // GXCopyDisp -> bridge ke Aurora
            static int gx_frames = 0;
            gx_frames++;
            if (gx_frames <= 5) {
                hle_log(out_log, out_cap, &pos, "[HLE] GXCopyDisp #%d xfb=0x%08X clear=%u (step %u)\n",
                        gx_frames, cpu.gpr[3], cpu.gpr[4], step);
            }
            if (g_gx_copy_disp_cb) g_gx_copy_disp_cb(cpu.gpr[3], cpu.gpr[4]);
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x8022FA40u) { // VIConfigure
            static int vi_cfg = 0;
            if (++vi_cfg <= 2) {
                hle_log(out_log, out_cap, &pos, "[HLE] VIConfigure(rmode=0x%08X) step=%u\n", cpu.gpr[3], step);
            }
        }
        if (cpu.pc == 0x80230378u) { // VISetNextFrameBuffer
            static int vi_fb = 0;
            if (++vi_fb <= 2) {
                hle_log(out_log, out_cap, &pos, "[HLE] VISetNextFrameBuffer(0x%08X) step=%u\n", cpu.gpr[3], step);
            }
        }
        if (cpu.pc == 0x8022F578u) {
            static int vi_ticks = 0;
            vi_ticks++;
            if (vi_ticks <= 5) {
                hle_log(out_log, out_cap, &pos, "[HLE] VIWaitForRetrace tick #%d (step %u)\n", vi_ticks, step);
            }
            if (g_vi_retrace_cb) {
                g_vi_retrace_cb();
            } else if (vi_ticks >= 5) {
                hle_log(out_log, out_cap, &pos, "[HLE] 5 VBlank ticks reached!\n");
                break;
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc >= 0x802314C4u && cpu.pc < 0x802315E4u) {
            static int skip_fm = 0;
            if (skip_fm < 3) {
                hle_log(out_log, out_cap, &pos, "[HLE] SKIP FMUSIC_StopAllSongs @ 0x%08X (step %u)\n", cpu.pc, step);
            }
            skip_fm++;
            if (cpu.pc >= 0x802314D4u) {
                uint32_t sp = cpu.gpr[1] & 0x01FFFFFFu;
                const uint8_t *m = cpu.ram;
                #define BE32(off) (((uint32_t)m[(off)]<<24)|((uint32_t)m[(off)+1]<<16)|((uint32_t)m[(off)+2]<<8)|(uint32_t)m[(off)+3])
                for (int r = 27; r <= 31; r++) {
                    cpu.gpr[r] = BE32((sp + 0x0Cu + (uint32_t)(r - 27) * 4u) & 0x01FFFFFFu);
                }
                cpu.lr = BE32((sp + 0x24u) & 0x01FFFFFFu);
                #undef BE32
                cpu.gpr[1] += 32u;
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc >= 0x8020856Cu && cpu.pc < 0x80209D60u) {
            static int skip_ar = 0;
            if (skip_ar < 3) {
                hle_log(out_log, out_cap, &pos, "[HLE] SKIP __ARChecksize @ 0x%08X -> LR=0x%08X (step %u)\n", cpu.pc, cpu.lr, step);
            }
            skip_ar++;
            if (cpu.pc >= 0x80208580u) {
                cpu.gpr[1] += 704u; // restore stack frame __ARChecksize (stwu r1, -704(r1))
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x800C733Cu && !hit_main) {
            hit_main = 1;
            hle_log(out_log, out_cap, &pos, "[HLE] HIT EvilEngine main() @ 0x%08X (step %u)!\n", cpu.pc, step);
        }
        if (hle_apply_pre_hooks(&cpu)) continue;

        g_hle_crash_step = step; g_hle_crash_pc = cpu.pc; g_hle_crash_lr = cpu.lr;
        g_hle_crash_r3 = cpu.gpr[3]; g_hle_crash_r4 = cpu.gpr[4]; g_hle_crash_r5 = cpu.gpr[5];
        uint32_t before_pc = cpu.pc;
        int ok = dolrecomp_call(&cpu, before_pc);
        executed++;
        last_pc = cpu.pc;

        if (cpu.exception && cpu.pc == 0x00000800u) {
            static int fp_fix = 0;
            if (fp_fix < 20) {
                fp_fix++;
                cpu.msr |= 0x2000u;
                cpu.exception = 0;
                cpu.program_exception = 0;
                cpu.pc = before_pc;
                continue;
            }
        }
        if (cpu.exception && cpu.pc == 0x00000700u && cpu.lr == 0x80223C40u) {
            cpu.exception = 0;
            cpu.program_exception = 0;
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.exception && (cpu.pc == 0x00000700u || cpu.pc == 0x00000800u) &&
            before_pc >= 0x80208100u && before_pc <= 0x80208260u) {
            if (cpu.pc == 0x00000800u) cpu.msr |= 0x2000u;
            cpu.exception = 0;
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.exception && cpu.pc == 0x00000700u &&
            before_pc >= 0x80220000u && before_pc < 0x80235000u && os_traps < 50) {
            os_traps++;
            cpu.exception = 0;
            cpu.pc = cpu.lr;
            continue;
        }
        if (cpu.pc == 0x00000000u && before_pc != 0u && !(before_pc >= 0x802801A0u && before_pc <= 0x8029FFFFu)) {
            {
                static uint32_t seen_null[128]; static int n_seen = 0; int dup = 0;
                for (int i = 0; i < n_seen; i++) if (seen_null[i] == before_pc) { dup = 1; break; }
                if (!dup && n_seen < 128) seen_null[n_seen++] = before_pc;
                if (0 && !dup) hle_log(out_log, out_cap, &pos, "[HLE] NULL call from=0x%08X LR=0x%08X step=%u\n", before_pc, cpu.lr, step);
            }
        }
        if (cpu.pc == 0x00000000u && before_pc != 0u && null_calls < 100000) {
            null_calls++;
            cpu.exception = 0;
            if (cpu.lr == 0x00000000u) {
                hle_log(out_log, out_cap, &pos, "[HLE] OSInit/Boot returned cleanly @ 0x%08X (step %u)\n", before_pc, step);
                break;
            }
            cpu.pc = cpu.lr;
            continue;
        }
        if (!ok || cpu.exception) {
            /* stop_ring */ for (uint32_t ri = 0; ri < 12; ri++) hle_log(out_log, out_cap, &pos, "[HLE]   stop_pc[-%u]=0x%08X\n", 12u - ri, pc_ring[(pc_ridx - 12u + ri) & 31u]);
            hle_log(out_log, out_cap, &pos, "[HLE] STOP pc=0x%08X from=0x%08X ok=%d exc=%u step=%u\n",
                    cpu.pc, before_pc, ok, (unsigned)cpu.exception, step);
            break;
        }
    }
        g_hle_in_cpu = 0;
    } else {
        hle_log(out_log, out_cap, &pos,
            "[HLE] CAUGHT SIGNAL %d @ step=%u pc=0x%08X lr=0x%08X r3=0x%08X r4=0x%08X r5=0x%08X\n",
            g_hle_sig, g_hle_crash_step, g_hle_crash_pc, g_hle_crash_lr,
            g_hle_crash_r3, g_hle_crash_r4, g_hle_crash_r5);
    }
    sigaction(SIGSEGV, &sa_old_segv, NULL);
    sigaction(SIGBUS, &sa_old_bus, NULL);
    sigaction(SIGABRT, &sa_old_abrt, NULL);


    hle_log(out_log, out_cap, &pos, "[HLE] GXWGFifo: writes=%u bytes=%u cap=%u\n", g_wg_writes, g_wg_bytes, g_wg_cap_len);
    if (g_wg_cap_len > 0u) {
        char hx[200]; size_t hp = 0;
        for (uint32_t i = 0; i < g_wg_cap_len && i < 64u && hp + 4 < sizeof(hx); i++)
            hp += (size_t)snprintf(hx + hp, sizeof(hx) - hp, "%02X ", g_wg_cap[i]);
        hle_log(out_log, out_cap, &pos, "[HLE] FIFO[0..%u]: %s\n", g_wg_cap_len - 1u, hx);
    }
    for (uint32_t i = 0; i < g_wg_ev_n; i++)
        hle_log(out_log, out_cap, &pos, "[HLE] WG[%u] sz=%u val=0x%08X\n", i, g_wg_ev_sz[i], (uint32_t)g_wg_ev_val[i]);
    for (uint32_t i = 0; i < g_pkr_log_n; i++) {
        char nm[32] = {0}; uint32_t np = g_pkr_r4[i] & 0x01FFFFFFu;
        for (int k = 0; k < 31 && np + k < 0x01800000u; k++) { uint8_t c = cpu.ram[np + k]; if (!c) break; nm[k] = (c >= 32 && c < 127) ? (char)c : '?'; }
        hle_log(out_log, out_cap, &pos, "[HLE] PKR_ReadInit[%u]: '%s' LR=0x%08X r5=0x%08X\n", i, nm, g_pkr_lr[i], g_pkr_r5[i]);
    }
    hle_log(out_log, out_cap, &pos, "[HLE] FSEM: hits=%u lastLR=0x%08X lrs=%08X %08X %08X %08X %08X %08X\n", g_fsem_hits, g_fsem_last_lr, g_fsem_lrs[0], g_fsem_lrs[1], g_fsem_lrs[2], g_fsem_lrs[3], g_fsem_lrs[4], g_fsem_lrs[5]);
    hle_log(out_log, out_cap, &pos, "[HLE] HIPL tbl=0x%08X fn0(create)=0x%08X fn5(read)=0x%08X fn11(spot)=0x%08X\n", g_hipl_tbl, g_hipl_fn0, g_hipl_fn5, g_hipl_fn11);
    hle_log(out_log, out_cap, &pos, "[HLE] LoadStep: PKRLoadStep=%u xSTLoadStep=%u xSTQueue=%u zSceneLoad=%u\n", g_ls_pkr, g_ls_xst, g_ls_qsa, g_ls_zsl);
    hle_log(out_log, out_cap, &pos, "[HLE] PKR ret (%u):", g_pkr_ret_n);
    for (uint32_t i = 0; i < g_pkr_ret_n; i++) hle_log(out_log, out_cap, &pos, " 0x%08X", g_pkr_ret[i]);
    hle_log(out_log, out_cap, &pos, "\n");
    hle_log(out_log, out_cap, &pos, "[HLE] PKR: init=%u step=%u iFileOpen=%u bootLR=0x%08X\n", g_pkr_init, g_pkr_step, g_ifile_open, g_boot_lr);
    hle_log(out_log, out_cap, &pos, "[HLE] PKRdbg: poll=%u pollRet=%u memRes=%u find=%u xSTRet=%u\n", g_hipl_poll, g_hipl_poll_ret, g_pkr_memres, g_pkr_find, g_pkr_step_ret);
    hle_log(out_log, out_cap, &pos, "[HLE] iFileSlots: busy=%u s0=(%u,0x%08X) s1=(%u,0x%08X) s2=(%u,0x%08X) s3=(%u,0x%08X)\n", g_if_busy, g_if_st[0], g_if_cb[0], g_if_st[1], g_if_cb[1], g_if_st[2], g_if_cb[2], g_if_st[3], g_if_cb[3]);
    hle_log(out_log, out_cap, &pos, "[HLE] HIPLra: cnt=%u fn=0x%08X r4=0x%08X r5=0x%08X r6=%u r7=%u ret=%u\n", g_ra_cnt, g_ra_fn, g_ra_r4, g_ra_r5, g_ra_r6, g_ra_r7, g_ra_ret);
    hle_log(out_log, out_cap, &pos, "[HLE] HIPLrb: cnt=%u h=0x%08X dst=0x%08X len=%u mode=%u async=%u blk=%u ret=%u\n", g_rb_cnt, g_rb_h, g_rb_dst, g_rb_len, g_rb_mode, g_rb_async, g_rb_blk, g_rb_ret);
    hle_log(out_log, out_cap, &pos, "[HLE] PKRstate: hits=%u active=%u curLayer=0x%08X tag=0x%08X curRead=0x%08X ret=%u\n", g_pkr_hits_end, g_pkr_active, g_pkr_cur_layer, g_last_layer_tag, g_pkr_cur_read, g_pkr_step_ret);
    for (uint32_t i = 0; i < g_samp_n; i++) {
        hle_log(out_log, out_cap, &pos, "[HLE] SAMP step=%u pc=0x%08X lr=0x%08X\n", g_samp_step[i], g_samp_pc[i], g_samp_lr[i]);
    }
    hle_log(out_log, out_cap, &pos, "[HLE] HIP loader: create=%u bfdRead=%u status=%u toc=%u hipa=%u pack=%u\n", g_hip_create, g_hip_bfdread, g_hip_status, g_hip_toc, g_hip_hipa, g_hip_pack);
    hle_log(out_log, out_cap, &pos, "[HLE] DVD extra: fastOpen=%u open=%u readAbs=%u readCB=%u\n", g_cnt_fastopen, g_cnt_open, g_cnt_readabs, g_cnt_readcb);
    for (uint32_t i = 0; i < g_tex_log_n; i++)
        hle_log(out_log, out_cap, &pos, "[HLE] TEX[%u]: img=0x%08X %ux%u fmt=%u\n", i, g_tex_img[i], g_tex_w[i], g_tex_h[i], g_tex_fmt[i]);
    {
        uint32_t nz0 = 0, nz1 = 0;
        for (uint32_t k = 0; k < 256u * 240u * 4u; k++) {
            if (0x001A8020u + k < 0x01800000u && cpu.ram[0x001A8020u + k]) nz0++;
            if (0x00619BA0u + k < 0x01800000u && cpu.ram[0x00619BA0u + k]) nz1++;
        }
        hle_log(out_log, out_cap, &pos, "[HLE] TEX nonZero: 0x001A8020=%u/245760 0x80619BA0=%u/245760\n", nz0, nz1);
    }
    hle_log(out_log, out_cap, &pos, "[HLE] GX draw: proj=%u mtx=%u vp=%u vdesc=%u vfmt=%u begin=%u texInit=%u texLoad=%u copyDisp=%u\n",
            gxd_proj, gxd_mtx, gxd_vp, gxd_vdesc, gxd_vfmt, gxd_begin, gxd_texinit, gxd_texload, gxd_copydisp);
    hle_log(out_log, out_cap, &pos, "[HLE] xRenderStateBlendAndZModesSet hits=%u lastLR=0x%08X r3=%u r4=%u r5=%u\n",
            xrs_hits, xrs_last_lr, xrs_last_r3, xrs_last_r4, xrs_last_r5);
hle_log(out_log, out_cap, &pos, "[HLE] GX calls: init=%u clear=%u scissor=%u blend=%u colUpd=%u alphaUpd=%u zMode=%u tev=%u drawDone=%u showRaster=%u\n", cnt_gx_init, cnt_gx_clear, cnt_gx_scis, cnt_gx_blend, cnt_gx_col, cnt_gx_alpha, cnt_gx_z, cnt_gx_tev, cnt_gx_dd, cnt_gx_sr);
    hle_log(out_log, out_cap, &pos,
            "[HLE] Done: steps=%u last_pc=0x%08X OSInit=%d DVDInit=%d main=%d\n",
            executed, last_pc, hit_osinit, hit_dvdinit, hit_main);

    cpu_free(&cpu);
    return (int)executed;
}
