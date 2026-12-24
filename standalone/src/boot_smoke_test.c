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

    uint32_t text_off[7], data_off[11];
    uint32_t text_addr[7], data_addr[11];
    uint32_t text_size[7], data_size[11];

    for (int i = 0; i < 7; i++) {
        text_off[i]  = dol_read_be32(dol + 0x00 + i * 4);
        text_addr[i] = dol_read_be32(dol + 0x48 + i * 4);
        text_size[i] = dol_read_be32(dol + 0x90 + i * 4);
        if (text_size[i]) {
            uint32_t pa = text_addr[i] & 0x01FFFFFFu;
            if (pa + text_size[i] <= cpu->ram_size) {
                memcpy(cpu->ram + pa, dol + text_off[i], text_size[i]);
                printf("[LOAD] .text%d -> 0x%08X (size 0x%X)\n", i, text_addr[i], text_size[i]);
            }
        }
    }
    for (int i = 0; i < 11; i++) {
        data_off[i]  = dol_read_be32(dol + 0x1C + i * 4);
        data_addr[i] = dol_read_be32(dol + 0x64 + i * 4);
        data_size[i] = dol_read_be32(dol + 0xAC + i * 4);
        if (data_size[i]) {
            uint32_t pa = data_addr[i] & 0x01FFFFFFu;
            if (pa + data_size[i] <= cpu->ram_size) {
                memcpy(cpu->ram + pa, dol + data_off[i], data_size[i]);
                printf("[LOAD] .data%d -> 0x%08X (size 0x%X)\n", i, data_addr[i], data_size[i]);
            }
        }
    }

    uint32_t bss_addr = dol_read_be32(dol + 0xD8);
    uint32_t bss_size = dol_read_be32(dol + 0xDC);
    uint32_t entry    = dol_read_be32(dol + 0xE0);
    if (bss_size) {
        uint32_t pa = bss_addr & 0x01FFFFFFu;
        if (pa + bss_size <= cpu->ram_size) {
            memset(cpu->ram + pa, 0, bss_size);
        }
    }

    *out_entry = entry;
    free(dol);
    return 1;
}

int main(int argc, char** argv) {
    const char* dol_path = (argc > 1) ? argv[1] : "orig/US/sys/main.dol";
    CPUState cpu;
    memset(&cpu, 0, sizeof(cpu));

    if (!cpu_init(&cpu)) {
        fprintf(stderr, "cpu_init() gagal!\n");
        return 1;
    }
    cpu_reset(&cpu);
    printf("[CPU] MEM1 siap: %u bytes (%u MB)\n", cpu.ram_size, cpu.ram_size / (1024 * 1024));

    uint32_t entry = 0;
    if (!load_dol_into_ram(dol_path, &cpu, &entry)) {
        fprintf(stderr, "Gagal memuat DOL: %s\n", dol_path);
        cpu_free(&cpu);
        return 1;
    }

    cpu.pc = entry;
    cpu.gpr[1] = 0x817FF000u; // Initial GameCube stack pointer (top of MEM1)
    cpu.msr |= 0x00002000u; // MSR_FP: enable floating-point / paired-singles
    printf("[BOOT] Memulai eksekusi native ARM64 di entry 0x%08X\n", cpu.pc);

    for (u32 step = 0; step < 200; step++) {
        u32 before_pc = cpu.pc;
        int ok = dolrecomp_call(&cpu, before_pc);
        printf("[STEP %02u] PC 0x%08X -> 0x%08X | LR=0x%08X SP=0x%08X R3=0x%08X | ok=%d exc=%u\n",
               step, before_pc, cpu.pc, cpu.lr, cpu.gpr[1], cpu.gpr[3], ok, (unsigned)cpu.exception);
        if (cpu.exception && cpu.pc == 0x00000700u && cpu.lr == 0x80223C40u) {
            printf("[HOOK] Melewati ICFlashInvalidate (HID0) -> resume ke LR=0x%08X\n", cpu.lr);
            cpu.exception = 0;
            cpu.program_exception = 0;
            cpu.pc = cpu.lr;
            continue;
        }
        if (!ok || cpu.exception) {
            printf("[STOP] Berhenti di PC=0x%08X (ok=%d, exception=%u)\n",
                   cpu.pc, ok, (unsigned)cpu.exception);
            break;
        }
    }

    cpu_free(&cpu);
    return 0;
}
