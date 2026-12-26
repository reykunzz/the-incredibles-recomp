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
static bool g_cpu_ok = false;
static void* g_mod_handle = NULL;

typedef const char* (*fn_str_t)(void);
typedef uint32_t (*fn_u32_t)(void);
typedef int (*fn_run_boot_t)(const uint8_t* dol, size_t sz, uint32_t max_steps, char* log, size_t cap);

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
    uint32_t to_read = 64;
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

static uint8_t* read_entire_file(const char* path, size_t* out_sz) {
  FILE* f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz <= 0) { fclose(f); return NULL; }
  uint8_t* buf = (uint8_t*)malloc((size_t)sz);
  if (!buf) { fclose(f); return NULL; }
  size_t got = fread(buf, 1, (size_t)sz, f);
  fclose(f);
  if (got != (size_t)sz) { free(buf); return NULL; }
  *out_sz = (size_t)sz;
  return buf;
}

static void draw_frame(uint32_t frame) {
  uint8_t pulse = (uint8_t)(30 + ((frame * 2) % 90));
  GXColor color;

  if (g_dvd_ok && g_files_ok && g_mod_ok && g_cpu_ok) {
    // UNGU/MAGENTA: 4-in-1! .rvz + files + module + REAL ARM64 CPU OSInit/DVDInit DONE!
    color = (GXColor){ .r = 18, .g = 22, .b = 32, .a = 255 }; /* calm dark slate */
  } else if (g_dvd_ok && g_files_ok && g_mod_ok) {
    // CYAN: .rvz + files + module OK (belum jalankan main.dol)
    color = (GXColor){ .r = 12, .g = (uint8_t)(120 + pulse), .b = (uint8_t)(145 + pulse), .a = 255 };
  } else {
    color = (GXColor){ .r = (uint8_t)(110 + pulse / 2), .g = (uint8_t)(28 + pulse / 6), .b = 18, .a = 255 };
  }

  GXSetCopyClear(color, GX_MAX_Z24);
}

typedef void (*fn_set_dvd_t)(int (*open_cb)(const char*), int (*read_cb)(const char*, void*, uint32_t, uint32_t));
static uint32_t g_dvd_resolve_logs = 0;
static bool rotu_try_open_case(const char* cand, DVDFileInfo* fi) {
  memset(fi, 0, sizeof(*fi));
  if (DVDOpen((char*)cand, fi)) return true;
  char lower[160] = {0};
  for (int i = 0; i < 159 && cand[i]; i++) {
    char c = cand[i];
    lower[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
  }
  memset(fi, 0, sizeof(*fi));
  return DVDOpen(lower, fi);
}
static bool rotu_try_dvd_open(const char* path, DVDFileInfo* fi, bool log_hit) {
  if (!path || !path[0]) return false;
  if (rotu_try_open_case(path, fi)) return true;
  const char* base = (path[0] == '/') ? path + 1 : path;
  if (base[0] && base[1] && !strchr(base, '/')) {
    char cand[160];
    snprintf(cand, sizeof(cand), "/%c%c/%s", base[0], base[1], base);
    if (rotu_try_open_case(cand, fi)) {
      if (log_hit && g_dvd_resolve_logs < 16u) {
        g_dvd_resolve_logs++;
        boot_log("[DVD] RESOLVED '%s' -> '%s' (%u bytes)", path, cand, fi->length);
      }
      return true;
    }
    const char* dirs[] = { "MN", "PL", "UT", "UI", "BOOT", "boot", "GLOBAL", "global", "ASSETS", "assets", NULL };
    for (int d = 0; dirs[d]; d++) {
      snprintf(cand, sizeof(cand), "/%s/%s", dirs[d], base);
      if (rotu_try_open_case(cand, fi)) {
        if (log_hit && g_dvd_resolve_logs < 16u) {
          g_dvd_resolve_logs++;
          boot_log("[DVD] RESOLVED '%s' -> '%s' (%u bytes)", path, cand, fi->length);
        }
        return true;
      }
    }
  }
  return false;
}
static int rotu_dvd_open_bridge(const char* path) {
  DVDFileInfo fi;
  if (!rotu_try_dvd_open(path, &fi, true)) return -1;
  uint32_t len = fi.length;
  DVDClose(&fi);
  return (int)len;
}
static int rotu_dvd_read_bridge(const char* path, void* dst, uint32_t len, uint32_t offset) {
  if (!path || !dst || len == 0) return -1;
  DVDFileInfo fi;
  if (!rotu_try_dvd_open(path, &fi, false)) return -1;
  int rd = DVDReadPrio(&fi, dst, (s32)len, (s32)offset, 2);
  DVDClose(&fi);
  return rd;
}

typedef void (*fn_set_vi_gx_t)(void (*vi_cb)(void), void (*gx_cb)(uint32_t, uint32_t));
static uint32_t g_vi_retrace_count = 0;
static uint32_t g_gx_copy_count = 0;
static bool g_aurora_ready = false;

static void rotu_vi_retrace_bridge(void) {
  g_vi_retrace_count++;
  if (g_aurora_ready && (g_vi_retrace_count % 2u) == 0u) {
    aurora_update();
  }
}


typedef void (*fn_set_gx_fifo_t)(void (*cb)(uint32_t, uint32_t));
typedef struct {
  float x[4], y[4], u[4], v[4];
} RotuFifoQuad;
static RotuFifoQuad g_fifo_quads[1024];
static uint32_t g_fifo_quad_count = 0;
static RotuFifoQuad g_fifo_quads_draw[1024];
static uint32_t g_fifo_quad_draw_count = 0;
typedef void (*fn_set_pad_t)(void (*cb)(uint16_t*, int8_t*, int8_t*));
static void rotu_pad_bridge(uint16_t* buttons, int8_t* sx, int8_t* sy) {
  uint16_t b = 0; int8_t x = 0, y = 0;
  const bool* k = SDL_GetKeyboardState(NULL);
  if (k) {
    if (k[SDL_SCANCODE_RETURN]) b |= 0x1000u;
    if (k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_Z]) b |= 0x0100u;
    if (k[SDL_SCANCODE_X]) b |= 0x0200u;
    if (k[SDL_SCANCODE_C]) b |= 0x0400u;
    if (k[SDL_SCANCODE_V]) b |= 0x0800u;
    if (k[SDL_SCANCODE_LEFT])  { b |= 0x0001u; x = -100; }
    if (k[SDL_SCANCODE_RIGHT]) { b |= 0x0002u; x =  100; }
    if (k[SDL_SCANCODE_DOWN])  { b |= 0x0004u; y = -100; }
    if (k[SDL_SCANCODE_UP])    { b |= 0x0008u; y =  100; }
  }
  if (buttons) *buttons = b;
  if (sx) *sx = x;
  if (sy) *sy = y;
}
static uint32_t g_fifo_state = 0; /* 0=idle, 1=wait_nverts, 2=read_verts */
static uint32_t g_fifo_nverts = 0;
static uint32_t g_fifo_fidx = 0;
static uint32_t g_fifo_raw[16];
static uint32_t g_fraw_snap[16];
static int g_fraw_ok = 0;

static float rotu_decode_fifo_f32(uint32_t bits) {
  if (bits == 0x59800000u) return 1.0f;
  float f = 0.0f;
  memcpy(&f, &bits, sizeof(f));
  if (f > 10000.0f || f < -10000.0f) return 0.0f;
  return f;
}

static void rotu_gx_fifo_bridge(uint32_t size, uint32_t value) {
  if (size == 1u) {
    uint8_t cmd = (uint8_t)(value & 0xFFu);
    if (cmd == 0x98u || cmd == 0x80u) { /* GX_TRIANGLESTRIP / GX_QUADS */
      g_fifo_state = 1u;
      g_fifo_fidx = 0u;
    } else if (cmd == 0x61u || cmd == 0x08u || cmd == 0x10u) {
      g_fifo_state = 0u;
    }
    return;
  }
  if (size == 2u && g_fifo_state == 1u) {
    g_fifo_nverts = value & 0xFFFFu;
    g_fifo_state = (g_fifo_nverts == 4u) ? 2u : 0u;
    g_fifo_fidx = 0u;
    return;
  }
  if (size == 4u && g_fifo_state == 2u) {
    if (g_fifo_fidx < 16u) g_fifo_raw[g_fifo_fidx++] = value;
    if (g_fifo_fidx == 16u) {
      if (!g_fraw_ok) { g_fraw_ok = 1; memcpy(g_fraw_snap, g_fifo_raw, sizeof(g_fraw_snap)); }
      if (g_fifo_quad_count < 1024u) {
        RotuFifoQuad* q = &g_fifo_quads[g_fifo_quad_count++];
        for (int i = 0; i < 4; i++) {
          q->x[i] = rotu_decode_fifo_f32(g_fifo_raw[i * 4 + 0]);
          q->y[i] = rotu_decode_fifo_f32(g_fifo_raw[i * 4 + 1]);
          q->u[i] = rotu_decode_fifo_f32(g_fifo_raw[i * 4 + 2]);
          q->v[i] = rotu_decode_fifo_f32(g_fifo_raw[i * 4 + 3]);
        }
      }
      g_fifo_state = 0u;
    }
  }
}

static void rotu_replay_fifo_quads(void) {
  const RotuFifoQuad* src = g_fifo_quad_draw_count ? g_fifo_quads_draw : g_fifo_quads;
  const uint32_t cnt = g_fifo_quad_draw_count ? g_fifo_quad_draw_count : g_fifo_quad_count;
  if (cnt == 0u) return;
  static int logged_q = 0;
  if (!logged_q) {
    logged_q = 1;
    uint32_t nz = 0;
    for (uint32_t k = 0; k < cnt; k++) {
      if (src[k].x[0]!=src[k].x[1] || src[k].x[0]!=src[k].x[2] || src[k].y[0]!=src[k].y[1] || src[k].y[0]!=src[k].y[2]) nz++;
    }
    boot_log("[GFX] FRAW0: %08X %08X %08X %08X %08X %08X %08X %08X", g_fraw_snap[0],g_fraw_snap[1],g_fraw_snap[2],g_fraw_snap[3],g_fraw_snap[4],g_fraw_snap[5],g_fraw_snap[6],g_fraw_snap[7]);
    boot_log("[GFX] FRAW1: %08X %08X %08X %08X %08X %08X %08X %08X", g_fraw_snap[8],g_fraw_snap[9],g_fraw_snap[10],g_fraw_snap[11],g_fraw_snap[12],g_fraw_snap[13],g_fraw_snap[14],g_fraw_snap[15]);
    boot_log("[GFX] QBOX: nz=%u/%u q0=(%.2f,%.2f)(%.2f,%.2f)(%.2f,%.2f)(%.2f,%.2f)", nz, cnt, src[0].x[0],src[0].y[0],src[0].x[1],src[0].y[1],src[0].x[2],src[0].y[2],src[0].x[3],src[0].y[3]);
  }
  { float idp[4][4] = {{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}; float idm[3][4] = {{1,0,0,0},{0,1,0,0},{0,0,1,0}}; GXSetViewport(0,0,640,480,0,1); GXSetProjection(idp, GX_ORTHOGRAPHIC); GXLoadPosMtxImm(idm, GX_PNMTX0); GXSetCurrentMtx(GX_PNMTX0); }
  GXSetScissor(0, 0, 640, 480);
  GXSetCullMode(GX_CULL_NONE);
  GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
  GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT1, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(GX_VTXFMT1, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
  GXSetNumChans(1);
  GXSetNumTexGens(0);
  GXSetNumTevStages(1);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
  GXSetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
  const uint32_t n = cnt > 256u ? 256u : cnt;
  for (uint32_t i = 0; i < n; i++) {
    const RotuFifoQuad* q = &src[i];
    GXBegin(GX_TRIANGLESTRIP, GX_VTXFMT1, 4);
    for (int v = 0; v < 4; v++) {
      float px = q->x[v] * 2.0f - 1.0f, py = q->y[v] * 2.0f - 1.0f;
      if (px < -2.0f) px = -2.0f; else if (px > 2.0f) px = 2.0f;
      if (py < -2.0f) py = -2.0f; else if (py > 2.0f) py = 2.0f;
      uint8_t cr = (uint8_t)((q->u[v] >= 0.0f && q->u[v] <= 1.0f) ? (q->u[v] * 255.0f) : (80 + (i * 17u) % 160u));
      uint8_t cg = (uint8_t)((q->v[v] >= 0.0f && q->v[v] <= 1.0f) ? (q->v[v] * 255.0f) : (120 + (i * 29u) % 120u));
      uint8_t cb = (uint8_t)(160u + ((i * 13u) & 63u));
      GXPosition3f32(px, py, 0.0f);
      GXColor4u8(cr, cg, cb, 180);
    }
    GXEnd();
  }
}

typedef void (*fn_set_gx_state_t)(void (*cb)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t));
static uint32_t g_gx_clear_rgba = 0x101828FFu;
static uint32_t g_gx_clear_z = 0x00FFFFFFu;

static uint32_t g_gx_op_cnt[16] = {0};
static uint32_t g_gx_begin_samp[8][3];
static uint32_t g_gx_begin_samp_n = 0;
static uint32_t g_gx_vdesc_samp[8][2];
static uint32_t g_gx_vdesc_samp_n = 0;
static uint32_t g_gx_tex_samp[8][2];
static uint32_t g_gx_tex_samp_n = 0;
static uint32_t g_gx_proj_type = 0xFFFFFFFFu;
static bool g_gx_has_scissor = false;
static uint32_t g_gx_scis[4] = {0, 0, 640, 480};

static void rotu_gx_state_bridge(uint32_t op, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
  if (op < 16u) g_gx_op_cnt[op]++;
  switch (op) {
    case 2u: /* GXSetCopyClear */
      g_gx_clear_rgba = a0;
      g_gx_clear_z = a1 & 0x00FFFFFFu;
      break;
    case 3u: /* GXSetScissor */
      g_gx_has_scissor = true;
      g_gx_scis[0] = a0; g_gx_scis[1] = a1; g_gx_scis[2] = a2; g_gx_scis[3] = a3;
      break;
    case 10u: /* RwCameraShowRaster */
      g_gx_copy_count++;
      break;
    case 11u: /* GXBegin: prim, vtxfmt, nverts */
      if (g_gx_begin_samp_n < 8u) {
        g_gx_begin_samp[g_gx_begin_samp_n][0] = a0;
        g_gx_begin_samp[g_gx_begin_samp_n][1] = a1;
        g_gx_begin_samp[g_gx_begin_samp_n][2] = a2;
        g_gx_begin_samp_n++;
      }
      break;
    case 12u: /* GXSetVtxDesc: attr, type */
      if (g_gx_vdesc_samp_n < 8u) {
        g_gx_vdesc_samp[g_gx_vdesc_samp_n][0] = a0;
        g_gx_vdesc_samp[g_gx_vdesc_samp_n][1] = a1;
        g_gx_vdesc_samp_n++;
      }
      break;
    case 13u: /* GXSetProjection: mtx, type */
      g_gx_proj_type = a1;
      break;
    case 14u: /* GXInitTexObj: obj, ptr, w, h */
      if (g_gx_tex_samp_n < 8u) {
        g_gx_tex_samp[g_gx_tex_samp_n][0] = a2;
        g_gx_tex_samp[g_gx_tex_samp_n][1] = a3;
        g_gx_tex_samp_n++;
      }
      break;
    default:
      break;
  }
}

static void rotu_gx_copy_disp_bridge(uint32_t xfb_va, uint32_t clear_fb) {
  (void)xfb_va;
  (void)clear_fb;
  g_gx_copy_count++;
  /* Frame swap dilakukan di main loop Aurora agar aman dari abort WebGPU/Dawn */
}

int aurora_main(int argc, char* argv[]) {
  const char* disc_path = NULL;
  const char* module_path = NULL;
  const char* dol_path = NULL;
  const char* log_path = NULL;

  for (int i = 1; i + 1 < argc; i++) {
    if (strcmp(argv[i], "--disc") == 0) disc_path = argv[++i];
    else if (strcmp(argv[i], "--module") == 0) module_path = argv[++i];
    else if (strcmp(argv[i], "--dol") == 0) dol_path = argv[++i];
    else if (strcmp(argv[i], "--log") == 0) log_path = argv[++i];
  }

  if (log_path && log_path[0]) g_log_file = fopen(log_path, "w");
  boot_log("=== RotuHost v0.10.2-fifo-raw-mtx ===");

  if (disc_path && disc_path[0]) {
    g_dvd_ok = aurora_dvd_open(disc_path);
    boot_log("[RVZ] open=%d FST=%d", g_dvd_ok ? 1 : 0, g_dvd_ok ? (int)aurora_dvd_base_entry_count() : 0);
  }

  fn_run_boot_t fn_boot = NULL;
fn_set_dvd_t fn_set_dvd = NULL;
  fn_set_vi_gx_t fn_set_vi_gx = NULL;
  if (module_path && module_path[0]) {
    g_mod_handle = dlopen(module_path, RTLD_NOW);
    if (g_mod_handle) {
      fn_str_t fn_id = (fn_str_t)dlsym(g_mod_handle, "rotu_get_game_id");
      fn_u32_t fn_ep = (fn_u32_t)dlsym(g_mod_handle, "rotu_get_entry_point");
      fn_boot = (fn_run_boot_t)dlsym(g_mod_handle, "rotu_hle_run_boot_mem");
      fn_set_dvd = (fn_set_dvd_t)dlsym(g_mod_handle, "rotu_hle_set_dvd_callbacks");
      fn_set_vi_gx = (fn_set_vi_gx_t)dlsym(g_mod_handle, "rotu_hle_set_vi_gx_callbacks");
      boot_log("[MOD] OK id=%s entry=0x%08X hle=%s",
               fn_id ? fn_id() : "?",
               fn_ep ? fn_ep() : 0u,
               fn_boot ? "YES" : "NO");
      g_mod_ok = true;
    } else {
      boot_log("[MOD] dlopen FAILED: %s", dlerror());
    }
  }

  if (g_dvd_ok) {
    DVDInit();
    if (fn_set_dvd) {
      fn_set_dvd(rotu_dvd_open_bridge, rotu_dvd_read_bridge);
      boot_log("[DVD] HLE callbacks connected to Aurora (.rvz)");
    }
    if (fn_set_vi_gx) {
      fn_set_vi_gx(rotu_vi_retrace_bridge, rotu_gx_copy_disp_bridge);
      fn_set_gx_state_t fn_set_gx_state = (fn_set_gx_state_t)dlsym(g_mod_handle, "rotu_hle_set_gx_state_cb");
      fn_set_pad_t fn_set_pad = (fn_set_pad_t)dlsym(g_mod_handle, "rotu_hle_set_pad_cb");
      if (fn_set_pad) { fn_set_pad(rotu_pad_bridge); boot_log("[PAD] Live input bridge connected"); }
      if (fn_set_gx_state) {
        g_aurora_ready = true;
        fn_set_gx_state(rotu_gx_state_bridge);
        boot_log("[GFX] GX state bridge connected to Aurora (10 ops)");
        fn_set_gx_fifo_t fn_set_gx_fifo = (fn_set_gx_fifo_t)dlsym(g_mod_handle, "rotu_hle_set_gx_fifo_cb");
        if (fn_set_gx_fifo) {
          fn_set_gx_fifo(rotu_gx_fifo_bridge);
          boot_log("[GFX] GXWGFifo replay bridge connected to Aurora");
        }
      }
      boot_log("[GFX] VI/GX HLE callbacks connected to Aurora");
    }
  }
  if (g_mod_ok && fn_boot && dol_path && dol_path[0]) {
    size_t dol_sz = 0;
    uint8_t* dol_buf = read_entire_file(dol_path, &dol_sz);
    if (dol_buf) {
      boot_log("[CPU] Booting main.dol (%zu bytes) inside :game...", dol_sz);
      char hle_log[32768];
      int steps = fn_boot(dol_buf, dol_sz, 2000000u, hle_log, sizeof(hle_log));
      free(dol_buf);
      if (steps > 0) {
        g_cpu_ok = true;
        boot_log("[CPU] Returned %d steps (VI=%u GX=%u)", steps, g_vi_retrace_count, g_gx_copy_count);
        boot_log("[GFX] GX bridge ops: init=%u clear=%u scis=%u blend=%u col=%u alpha=%u z=%u tev=%u dd=%u sr=%u", g_gx_op_cnt[1], g_gx_op_cnt[2], g_gx_op_cnt[3], g_gx_op_cnt[4], g_gx_op_cnt[5], g_gx_op_cnt[6], g_gx_op_cnt[7], g_gx_op_cnt[8], g_gx_op_cnt[9], g_gx_op_cnt[10]);
      boot_log("[GFX] GX FIFO quads captured: %u", g_fifo_quad_count);
      boot_log("[GFX] GX detail: projType=%u scis=(%u,%u,%u,%u) beginS=%u vdescS=%u texS=%u",
               g_gx_proj_type, g_gx_scis[0], g_gx_scis[1], g_gx_scis[2], g_gx_scis[3],
               g_gx_begin_samp_n, g_gx_vdesc_samp_n, g_gx_tex_samp_n);
      for (uint32_t i = 0; i < g_gx_begin_samp_n; i++)
        boot_log("[GFX]   GXBegin[%u]: prim=0x%X fmt=%u nverts=%u", i, g_gx_begin_samp[i][0], g_gx_begin_samp[i][1], g_gx_begin_samp[i][2]);
      for (uint32_t i = 0; i < g_gx_vdesc_samp_n; i++)
        boot_log("[GFX]   GXSetVtxDesc[%u]: attr=%u type=%u", i, g_gx_vdesc_samp[i][0], g_gx_vdesc_samp[i][1]);
      for (uint32_t i = 0; i < g_gx_tex_samp_n; i++)
        boot_log("[GFX]   GXInitTexObj[%u]: %ux%u", i, g_gx_tex_samp[i][0], g_gx_tex_samp[i][1]);
        if (g_log_file) { fprintf(g_log_file, "%s", hle_log); fflush(g_log_file); }
        ALOGI("%s", hle_log);
      } else {
        boot_log("[CPU] Boot failed (ret=%d)", steps);
      }
    } else {
      boot_log("[CPU] Could not read --dol %s", dol_path);
    }
  } else {
    boot_log("[CPU] Waiting for main.dol (import via Select Disc) + updated .so");
  }

  const AuroraConfig config = {
      .appName = "Underminer Recomp",
      .logCallback = &rotu_log_callback,
  };
  AuroraInfo initInfo = aurora_initialize(argc, argv, &config);
  g_aurora_ready = true;
  boot_log("[GFX] Aurora OK (%ux%u)", initInfo.windowSize.width, initInfo.windowSize.height);

  if (g_dvd_ok) {
    DVDInit();
    uint32_t ini_len = probe_dvd_file("/in2.ini", true);
    uint32_t boot_len = probe_dvd_file("/BOOT.HIP", false);
    g_files_ok = (ini_len > 0 && boot_len > 0);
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
    { GXColor c_game = { (u8)(g_gx_clear_rgba >> 24), (u8)(g_gx_clear_rgba >> 16), (u8)(g_gx_clear_rgba >> 8), (u8)g_gx_clear_rgba }; GXSetCopyClear(c_game, g_gx_clear_z); }
    if (g_gx_has_scissor && g_gx_scis[2] > 0u && g_gx_scis[3] > 0u && g_gx_scis[0] < 640u && g_gx_scis[1] < 480u) {
      u32 sw = g_gx_scis[2] > 640u ? 640u : g_gx_scis[2];
      u32 sh = g_gx_scis[3] > 480u ? 480u : g_gx_scis[3];
      GXSetScissor(g_gx_scis[0], g_gx_scis[1], sw, sh);
    }
    draw_frame(frame++);
    rotu_replay_fifo_quads();
    aurora_end_frame();
  }

  if (g_dvd_ok) aurora_dvd_close();
  if (g_mod_handle) dlclose(g_mod_handle);
  if (g_log_file) { fclose(g_log_file); g_log_file = NULL; }
  aurora_shutdown();
  return 0;
}
