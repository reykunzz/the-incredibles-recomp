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
    uint32_t bss_addr = hle_be32(dol + 0xD8);
    uint32_t bss_size = hle_be32(dol + 0xDC);
    if (bss_size && bss_addr >= 0x80000000u && (bss_addr - 0x80000000u) + bss_size <= cpu->ram_size) {
        memset(cpu->ram + (bss_addr - 0x80000000u), 0, bss_size);
    }
    if (out_entry) *out_entry = hle_be32(dol + 0xE0);
    return 1;
}

static int hle_apply_pre_hooks(CPUState* cpu) {
    switch (cpu->pc) {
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

int rotu_hle_run_boot_mem(const uint8_t* dol, size_t dol_size, uint32_t max_steps, char* out_log, size_t out_cap) {
    size_t pos = 0;
    if (out_log && out_cap > 0) out_log[0] = '\0';

    CPUState cpu;
    memset(&cpu, 0, sizeof(cpu));
    if (!cpu_init(&cpu)) {
        hle_log(out_log, out_cap, &pos, "[HLE] cpu_init failed\n");
        return -1;
    }
    cpu_reset(&cpu);

    uint32_t entry = 0;
    if (!hle_load_dol(dol, dol_size, &cpu, &entry)) {
        hle_log(out_log, out_cap, &pos, "[HLE] invalid DOL image\n");
        cpu_free(&cpu);
        return -2;
    }

    cpu.pc = entry;
    cpu.gpr[1] = 0x817FF000u;
    cpu.msr |= 0x00002000u; // MSR_FP

    int os_traps = 0;
    int null_calls = 0;
    int hit_osinit = 0;
    int hit_dvdinit = 0;
    int hit_main = 0;
    uint32_t executed = 0;
    uint32_t last_pc = entry;

    for (uint32_t step = 0; step < max_steps; step++) {
        if (cpu.pc == 0x80223378u) hit_osinit = 1;
        if (cpu.pc == 0x802A28C0u) hit_dvdinit = 1;
        if (cpu.pc == 0x800C733Cu) {
            hit_main = 1;
            hle_log(out_log, out_cap, &pos, "[HLE] HIT EvilEngine main() @ 0x%08X (step %u)!\n", cpu.pc, step);
            break;
        }
        if (hle_apply_pre_hooks(&cpu)) continue;

        uint32_t before_pc = cpu.pc;
        int ok = dolrecomp_call(&cpu, before_pc);
        executed++;
        last_pc = cpu.pc;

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
        if (cpu.pc == 0x00000000u && before_pc != 0u && null_calls < 1) {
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
            hle_log(out_log, out_cap, &pos, "[HLE] STOP pc=0x%08X from=0x%08X ok=%d exc=%u step=%u\n",
                    cpu.pc, before_pc, ok, (unsigned)cpu.exception, step);
            break;
        }
    }

    hle_log(out_log, out_cap, &pos,
            "[HLE] Done: steps=%u last_pc=0x%08X OSInit=%d DVDInit=%d main=%d\n",
            executed, last_pc, hit_osinit, hit_dvdinit, hit_main);

    cpu_free(&cpu);
    return (int)executed;
}
