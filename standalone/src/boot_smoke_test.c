#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define DOLRECOMP_CPU_HEADER "cpu/cpu.h"
#include "generated.h"

static uint32_t dol_read_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |
           ((uint32_t)p[3]);
}

static int load_dol_into_ram(const char* path, CPUState* cpu, uint32_t* out_entry) {
    FILE* f = fopen(path, "rb");
    if (!f) { perror("fopen main.dol"); return 0; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0x100) { fclose(f); return 0; }

    uint8_t* dol = (uint8_t*)malloc((size_t)sz);
    if (!dol) { fclose(f); return 0; }
    if (fread(dol, 1, (size_t)sz, f) != (size_t)sz) {
        free(dol); fclose(f); return 0;
    }
    fclose(f);

    for (int i = 0; i < 7; i++) {
        uint32_t off  = dol_read_be32(dol + 0x00 + i * 4);
        uint32_t addr = dol_read_be32(dol + 0x48 + i * 4);
        uint32_t size = dol_read_be32(dol + 0x90 + i * 4);
        if (size) {
            uint32_t pa = addr & 0x01FFFFFFu;
            if (pa + size <= cpu->ram_size)
                memcpy(cpu->ram + pa, dol + off, size);
        }
    }
    for (int i = 0; i < 11; i++) {
        uint32_t off  = dol_read_be32(dol + 0x1C + i * 4);
        uint32_t addr = dol_read_be32(dol + 0x64 + i * 4);
        uint32_t size = dol_read_be32(dol + 0xAC + i * 4);
        if (size) {
            uint32_t pa = addr & 0x01FFFFFFu;
            if (pa + size <= cpu->ram_size)
                memcpy(cpu->ram + pa, dol + off, size);
        }
    }

    uint32_t bss_addr = dol_read_be32(dol + 0xD8);
    uint32_t bss_size = dol_read_be32(dol + 0xDC);
    *out_entry        = dol_read_be32(dol + 0xE0);
    if (bss_size) {
        uint32_t pa = bss_addr & 0x01FFFFFFu;
        if (pa + bss_size <= cpu->ram_size)
            memset(cpu->ram + pa, 0, bss_size);
    }

    free(dol);
    return 1;
}

static int apply_pre_hooks(CPUState* cpu) {
    switch (cpu->pc) {
        case 0x80224C38u: // ICFlashInvalidate
            printf("[HOOK] ICFlashInvalidate -> return LR=0x%08X\n", cpu->lr);
            cpu->pc = cpu->lr;
            return 1;
        case 0x80224E7Cu: // __OSCacheInit
            printf("[HOOK] __OSCacheInit -> return LR=0x%08X\n", cpu->lr);
            cpu->pc = cpu->lr;
            return 1;
        case 0x8020814Cu: // PPCMfhid0
            cpu->gpr[3] = 0x0011C464u; // typical Gekko HID0 value
            printf("[HOOK] PPCMfhid0 -> R3=0x%08X, return LR=0x%08X\n", cpu->gpr[3], cpu->lr);
            cpu->pc = cpu->lr;
            return 1;
        default:
            return 0;
    }
}

int main(int argc, char** argv) {
    const char* dol_path = (argc > 1) ? argv[1] : "orig/US/sys/main.dol";
    CPUState cpu;
    memset(&cpu, 0, sizeof(cpu));

    if (!cpu_init(&cpu)) { fprintf(stderr, "cpu_init() gagal!\n"); return 1; }
    cpu_reset(&cpu);

    uint32_t entry = 0;
    if (!load_dol_into_ram(dol_path, &cpu, &entry)) {
        fprintf(stderr, "Gagal memuat DOL: %s\n", dol_path);
        cpu_free(&cpu);
        return 1;
    }

    cpu.pc = entry;
    cpu.gpr[1] = 0x817FF000u;
    cpu.msr |= 0x00002000u; // MSR_FP
    printf("[BOOT] Start 0x%08X (MEM1=%u MB)\n", cpu.pc, cpu.ram_size / (1024 * 1024));

    for (u32 step = 0; step < 500000; step++) {
        if (apply_pre_hooks(&cpu)) continue;

        u32 before_pc = cpu.pc;
        int ok = dolrecomp_call(&cpu, before_pc);
        if (before_pc != cpu.pc || cpu.exception || !ok) {
            printf("[STEP %06u] PC 0x%08X -> 0x%08X | LR=0x%08X R3=0x%08X | ok=%d exc=%u\n",
                   step, before_pc, cpu.pc, cpu.lr, cpu.gpr[3], ok, (unsigned)cpu.exception);
        }

        if (cpu.exception && cpu.pc == 0x00000700u && cpu.lr == 0x80223C40u) {
            printf("[HOOK] Resume setelah ICFlashInvalidate -> LR=0x%08X\n", cpu.lr);
            cpu.exception = 0;
            cpu.program_exception = 0;
            cpu.pc = cpu.lr;
            continue;
        }
        if (!ok || cpu.exception) {
            printf("[STOP] Berhenti di PC=0x%08X (dari 0x%08X, LR=0x%08X, ok=%d, exc=%u)\n",
                   cpu.pc, before_pc, cpu.lr, ok, (unsigned)cpu.exception);
            break;
        }
    }

    cpu_free(&cpu);
    return 0;
}
