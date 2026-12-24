#include <jni.h>
#include <dlfcn.h>
#include <string>
#include <android/log.h>

#define LOG_TAG "RotuLauncher"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

static void* g_recomp_handle = nullptr;
static std::string g_loaded_info = "Belum ada modul .so dimuat";

typedef const char* (*rotu_info_fn)(void);
typedef int (*rotu_bool_fn)(void);

extern "C" JNIEXPORT jstring JNICALL
Java_com_reykunzz_rotu_MainActivity_getRuntimeStatus(JNIEnv* env, jobject /* this */) {
    std::string status =
        "Native bridge OK (arm64-v8a)\n"
        "Target: Rise of the Underminer (US/EU/JP)\n"
        "Simbol rotu: 14.955 fungsi (US GIQE78)\n"
        "Modul: " + g_loaded_info;
    return env->NewStringUTF(status.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_reykunzz_rotu_MainActivity_loadRecompModule(JNIEnv* env, jobject /* this */, jstring jpath) {
    const char* path = env->GetStringUTFChars(jpath, nullptr);
    if (!path) {
        return env->NewStringUTF("ERROR: path kosong");
    }

    if (g_recomp_handle) {
        dlclose(g_recomp_handle);
        g_recomp_handle = nullptr;
    }

    dlerror(); // clear previous error
    g_recomp_handle = dlopen(path, RTLD_LAZY);
    if (!g_recomp_handle) {
        const char* err = dlerror();
        std::string msg = std::string("GAGAL dlopen: ") + (err ? err : "unknown error");
        g_loaded_info = msg;
        LOGE("%s", msg.c_str());
        env->ReleaseStringUTFChars(jpath, path);
        return env->NewStringUTF(msg.c_str());
    }

    auto info_fn = reinterpret_cast<rotu_info_fn>(dlsym(g_recomp_handle, "rotu_get_module_info"));
    std::string info = info_fn ? info_fn() : "Modul .so termuat (ABI rotu_get_module_info tidak ditemukan)";
    g_loaded_info = info;
    LOGI("Loaded recomp module: %s -> %s", path, info.c_str());

    env->ReleaseStringUTFChars(jpath, path);
    return env->NewStringUTF(info.c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_reykunzz_rotu_MainActivity_isRecompReady(JNIEnv* /* env */, jobject /* this */) {
    if (!g_recomp_handle) return JNI_FALSE;
    auto host_fn = reinterpret_cast<rotu_bool_fn>(dlsym(g_recomp_handle, "rotu_is_host_connected"));
    if (host_fn && host_fn()) return JNI_TRUE;
    return JNI_FALSE;
}
