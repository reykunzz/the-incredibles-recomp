#include <aurora/aurora.h>
#include <aurora/dvd.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/dvd.h>
#include <dolphin/gx.h>
#include <dolphin/os.h>

#include <dlfcn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __ANDROID__
#include <android/log.h>
#define LOG_TAG "RotuHost"
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#else
#define ALOGI(...) do { printf(__VA_ARGS__); printf("\n"); } while (0)
#define ALOGW(...) do { fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } while (0)
#define ALOGE(...) do { fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } while (0)
#endif

static FILE* g_log_file = NULL;
static bool g_dvd_ok = false;
static bool g_files_ok = false;
static bool g_mod_ok = false;
static void* g_mod_handle = NULL;

static void boot_log(const char* fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);

  ALOGI("%s", buf);
  if (g_log_file) {
    fprintf(g_log_file, "%s\n", buf);
    fflush(g_log_file);
  }
}

static void rotu_log_callback(AuroraLogLevel level, const char* module, const char* message, unsigned int len) {
  (void)len;
  const char* mod = module ? module : "aurora";
  const char* msg = message ? message : "";
  switch (level) {
  case LOG_DEBUG:
  case LOG_INFO:
    ALOGI("[%s] %s", mod, msg);
    break;
  case LOG_WARNING:
    ALOGW("[%s] %s", mod, msg);
    break;
  case LOG_ERROR:
    boot_log("[ERROR:%s] %s", mod, msg);
    break;
  case LOG_FATAL:
    boot_log("[FATAL:%s] %s", mod, msg);
    abort();
  }
}

static uint32_t probe_dvd_file(const char* path, bool dump_head) {
  DVDFileInfo fi;
  memset(&fi, 0, sizeof(fi));
  if (!DVDOpen(path, &fi)) {
    boot_log("[DVD] FAIL open %s", path);
    return 0;
  }
  uint32_t len = fi.length;
  boot_log("[DVD] OK %s (%u bytes)", path, len);

  if (dump_head && len > 0) {
    uint8_t buf[96];
    uint32_t to_read = len < 64 ? len : 64;
    // DVDReadPrio membutuhkan ukuran kelipatan 32 byte
    to_read = (to_read + 31u) & ~31u;
    if (to_read > sizeof(buf)) to_read = 64;
    memset(buf, 0, sizeof(buf));
    s32 got = DVDReadPrio(&fi, buf, (s32)to_read, 0, 2);
    if (got > 0) {
      for (s32 i = 0; i < got; i++) {
        if (buf[i] == '\r' || buf[i] == '\n') buf[i] = ' ';
        else if (buf[i] < 32 || buf[i] > 126) buf[i] = '.';
      }
      buf[got] = '\0';
      boot_log("[DVD] %s head: %s", path, (const char*)buf);
    }
  }
  DVDClose(&fi);
  return len;
}

static void draw_frame(uint32_t frame) {
  uint8_t pulse = (uint8_t)(30 + ((frame * 2) % 90));
  GXColor color;

  if (g_dvd_ok && g_files_ok && g_mod_ok) {
    // CYAN/TOSKA: .rvz + in2.ini + BOOT.HIP + libGIQE78_recomp.so semuanya TERVERIFIKASI!
    color = (GXColor){ .r = 12, .g = (uint8_t)(120 + pulse), .b = (uint8_t)(145 + pulse), .a = 255 };
  } else if (g_dvd_ok && g_mod_ok) {
    // HIJAU: .rvz & modul OK, file probe belum lengkap
    color = (GXColor){ .r = 16, .g = (uint8_t)(110 + pulse), .b = 48, .a = 255 };
  } else {
    // MERAH/ORANYE: ada yang gagal
    color = (GXColor){ .r = (uint8_t)(110 + pulse / 2), .g = (uint8_t)(28 + pulse / 6), .b = 18, .a = 255 };
  }

  GXSetCopyClear(color, GX_MAX_Z24);
}

typedef const char* (*fn_str_t)(void);
typedef uint32_t (*fn_u32_t)(void);

int aurora_main(int argc, char* argv[]) {
  const char* disc_path = NULL;
  const char* module_path = NULL;
  const char* log_path = NULL;

  for (int i = 1; i + 1 < argc; i++) {
    if (strcmp(argv[i], "--disc") == 0) disc_path = argv[++i];
    else if (strcmp(argv[i], "--module") == 0) module_path = argv[++i];
    else if (strcmp(argv[i], "--log") == 0) log_path = argv[++i];
  }

  if (log_path && log_path[0]) {
    g_log_file = fopen(log_path, "w");
  }
  boot_log("=== RotuHost v0.6.0-dvd-cpu-bridge ===");

  if (disc_path && disc_path[0]) {
    g_dvd_ok = aurora_dvd_open(disc_path);
    if (g_dvd_ok) {
      boot_log("[RVZ] Opened OK! Base FST entries: %d", (int)aurora_dvd_base_entry_count());
    } else {
      boot_log("[RVZ] aurora_dvd_open FAILED for %s", disc_path);
    }
  } else {
    boot_log("[RVZ] Missing --disc argument");
  }

  if (module_path && module_path[0]) {
    g_mod_handle = dlopen(module_path, RTLD_NOW);
    if (g_mod_handle) {
      fn_str_t fn_info = (fn_str_t)dlsym(g_mod_handle, "rotu_get_module_info");
      fn_str_t fn_id = (fn_str_t)dlsym(g_mod_handle, "rotu_get_game_id");
      fn_u32_t fn_ep = (fn_u32_t)dlsym(g_mod_handle, "rotu_get_entry_point");
      const char* info = fn_info ? fn_info() : "(no symbol)";
      const char* gid = fn_id ? fn_id() : "(no symbol)";
      uint32_t ep = fn_ep ? fn_ep() : 0u;
      boot_log("[MOD] OK id=%s entry=0x%08X", gid, ep);
      boot_log("[MOD] info=%s", info);
      g_mod_ok = true;
    } else {
      boot_log("[MOD] dlopen FAILED: %s", dlerror());
    }
  } else {
    boot_log("[MOD] Missing --module argument");
  }

  const AuroraConfig config = {
      .appName = "Underminer Recomp",
      .logCallback = &rotu_log_callback,
  };
  AuroraInfo initInfo = aurora_initialize(argc, argv, &config);
  boot_log("[GFX] Aurora Vulkan/WebGPU OK (%ux%u)", initInfo.windowSize.width, initInfo.windowSize.height);

  if (g_dvd_ok) {
    DVDInit();
    uint32_t ini_len = probe_dvd_file("/in2.ini", true);
    uint32_t boot_len = probe_dvd_file("/BOOT.HIP", false);
    g_files_ok = (ini_len > 0 && boot_len > 0);
    boot_log("[DVD] Probe complete: files_ok=%d", g_files_ok ? 1 : 0);
  }

  bool exiting = false;
  bool paused = false;
  uint32_t frame = 0;

  while (!exiting) {
    const AuroraEvent* event = aurora_update();
    while (event != NULL && event->type != AURORA_NONE) {
      switch (event->type) {
      case AURORA_EXIT: exiting = true; break;
      case AURORA_PAUSED: paused = true; break;
      case AURORA_UNPAUSED: paused = false; break;
      case AURORA_WINDOW_RESIZED: initInfo.windowSize = event->windowSize; break;
      default: break;
      }
      ++event;
    }

    if (exiting || paused || !aurora_begin_frame()) continue;
    draw_frame(frame++);
    aurora_end_frame();
  }

  if (g_dvd_ok) aurora_dvd_close();
  if (g_mod_handle) dlclose(g_mod_handle);
  if (g_log_file) { fclose(g_log_file); g_log_file = NULL; }
  aurora_shutdown();
  return 0;
}
