#include <stdint.h>

/*
 * Minimal ABI shim exported by libGIQE78_recomp.so so the Android launcher
 * can verify and inspect the dynamically loaded ARM64 recompilation module
 * via dlopen() / dlsym().
 */
unsigned dolrecomp_call_depth = 0;

const char* rotu_get_module_info(void) {
    return "GIQE78 Recomp Module (ARM64) | 177 chunks | CPU code ready (awaiting GX/DSP host)";
}

const char* rotu_get_game_id(void) {
    return "GIQE78";
}

uint32_t rotu_get_entry_point(void) {
    return 0x8000328Cu;
}

int rotu_is_host_connected(void) {
    return 0;
}
