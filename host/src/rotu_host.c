#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/gx.h>
#include <dolphin/os.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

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
  // Animasi warna tema Underminer (merah-oranye-gelap) untuk verifikasi render GX/Vulkan hidup
  uint8_t pulse = (uint8_t)(40 + ((frame * 2) % 120));
  GXSetCopyClear(
      (GXColor){
          .r = (uint8_t)(80 + pulse / 2),
          .g = (uint8_t)(24 + pulse / 6),
          .b = 18,
          .a = 255,
      },
      GX_MAX_Z24);
}

int aurora_main(int argc, char* argv[]) {
  LOGI("aurora_main() started on Android!");
  const AuroraConfig config = {
      .appName = "Underminer Recomp",
      .logCallback = &rotu_log_callback,
  };
  AuroraInfo initInfo = aurora_initialize(argc, argv, &config);
  LOGI("Aurora initialized (window %ux%u)", initInfo.windowSize.width, initInfo.windowSize.height);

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

  aurora_shutdown();
  return 0;
}
