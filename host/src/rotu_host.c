#include <aurora/aurora.h>
#include <aurora/dvd.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/dvd.h>
#include <dolphin/gx.h>
#include <dolphin/os.h>

#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __ANDROID__
#include <android/log.h>
#define LOG_TAG "RotuHost"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#else
#define LOGI(...) do { printf(__VA_ARGS__); printf("\n"); } while (0)
#define LOGW(...) do { fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } while (0)
#define LOGE(...) do { fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } while (0)
#endif

static bool g_dvd_ok = false;
static bool g_mod_ok = false;
static void* g_mod_handle = NULL;

static void rotu_log_callback(AuroraLogLevel level, const char* module, const char* message, unsigned int len) {
  (void)len;
  switch (level) {
  case LOG_DEBUG:
  case LOG_INFO:
    LOGI("[%s] %s", module ? module : "aurora", message ? message : "");
    break;
  case LOG_WARNING:
    LOGW("[%s] %s", module ? module : "aurora", message ? message : "");
    break;
  case LOG_ERROR:
    LOGE("[%s] %s", module ? module : "aurora", message ? message : "");
    break;
  case LOG_FATAL:
    LOGE("[FATAL:%s] %s", module ? module : "aurora", message ? message : "");
    abort();
  }
}

static void draw_frame(uint32_t frame) {
  uint8_t pulse = (uint8_t)(40 + ((frame * 2) % 100));
  GXColor color;

  if (g_dvd_ok && g_mod_ok) {
    // HIJAU: .rvz (nod/DVD) AND libGIQE78_recomp.so keduanya aktif!
    color = (GXColor){ .r = 16, .g = (uint8_t)(110 + pulse), .b = 48, .a = 255 };
  } else if (g_dvd_ok) {
    // BIRU: .rvz aktif, modul belum/gagal
    color = (GXColor){ .r = 24, .g = 80, .b = (uint8_t)(120 + pulse), .a = 255 };
  } else if (g_mod_ok) {
    // KUNING: modul recomp aktif, .rvz belum/gagal
    color = (GXColor){ .r = (uint8_t)(140 + pulse), .g = (uint8_t)(110 + pulse / 2), .b = 16, .a = 255 };
  } else {
    // MERAH/ORANYE: keduanya belum terbuka
    color = (GXColor){ .r = (uint8_t)(100 + pulse / 2), .g = (uint8_t)(28 + pulse / 6), .b = 18, .a = 255 };
  }

  GXSetCopyClear(color, GX_MAX_Z24);
}

int aurora_main(int argc, char* argv[]) {
  LOGI("aurora_main() started (argc=%d)", argc);

  const char* disc_path = NULL;
  const char* module_path = NULL;
  for (int i = 1; i + 1 < argc; i++) {
    if (strcmp(argv[i], "--disc") == 0) {
      disc_path = argv[++i];
    } else if (strcmp(argv[i], "--module") == 0) {
      module_path = argv[++i];
    }
  }

  if (disc_path && disc_path[0]) {
    LOGI("Opening RVZ via aurora_dvd_open(%s)", disc_path);
    g_dvd_ok = aurora_dvd_open(disc_path);
    if (g_dvd_ok) {
      LOGI("RVZ opened! Base FST entries: %d", (int)aurora_dvd_base_entry_count());
    } else {
      LOGE("aurora_dvd_open FAILED for %s", disc_path);
    }
  } else {
    LOGW("No --disc argument provided");
  }

  if (module_path && module_path[0]) {
    LOGI("Loading recomp module via dlopen(%s)", module_path);
    g_mod_handle = dlopen(module_path, RTLD_NOW);
    if (g_mod_handle) {
      g_mod_ok = true;
      LOGI("dlopen OK! rotu_get_module_info=%p", dlsym(g_mod_handle, "rotu_get_module_info"));
    } else {
      LOGE("dlopen FAILED: %s", dlerror());
    }
  } else {
    LOGW("No --module argument provided");
  }

  const AuroraConfig config = {
      .appName = "Underminer Recomp",
      .logCallback = &rotu_log_callback,
  };
  AuroraInfo initInfo = aurora_initialize(argc, argv, &config);
  LOGI("Aurora initialized (window %ux%u, dvd=%d, mod=%d)",
       initInfo.windowSize.width, initInfo.windowSize.height, g_dvd_ok, g_mod_ok);

  if (g_dvd_ok) {
    DVDInit();
    LOGI("DVDInit() complete!");
  }

  bool exiting = false;
  bool paused = false;
  uint32_t frame = 0;

  while (!exiting) {
    const AuroraEvent* event = aurora_update();
    while (event != NULL && event->type != AURORA_NONE) {
      switch (event->type) {
      case AURORA_EXIT:
        exiting = true;
        break;
      case AURORA_PAUSED:
        paused = true;
        break;
      case AURORA_UNPAUSED:
        paused = false;
        break;
      case AURORA_WINDOW_RESIZED:
        initInfo.windowSize = event->windowSize;
        break;
      default:
        break;
      }
      ++event;
    }

    if (exiting || paused || !aurora_begin_frame()) {
      continue;
    }
    draw_frame(frame++);
    aurora_end_frame();
  }

  if (g_dvd_ok) {
    aurora_dvd_close();
  }
  if (g_mod_handle) {
    dlclose(g_mod_handle);
  }
  aurora_shutdown();
  return 0;
}
