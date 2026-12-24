#include <jni.h>
#include <string>

extern "C" JNIEXPORT jstring JNICALL
Java_com_reykunzz_rotu_MainActivity_getRuntimeStatus(JNIEnv* env, jobject /* this */) {
    std::string status = "Native bridge OK (arm64-v8a)\nTarget: Rise of the Underminer (US/EU/JP)\nSimbol US dari rotu: 14.955 fungsi\nStatus: Siap integrasi DolRecomp + ModernGekko";
    return env->NewStringUTF(status.c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_reykunzz_rotu_MainActivity_isRecompReady(JNIEnv* /* env */, jobject /* this */) {
    return JNI_FALSE;
}
