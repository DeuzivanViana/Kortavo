#include "platform/splash.h"

#ifdef __ANDROID__
#include <SDL3/SDL.h>
#include <jni.h>
#endif

namespace kortavo::platform {

#ifdef __ANDROID__
// Run by NativeForge itself, the program is in an app without this class, and that is fine.
void endSplash() {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto* activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env == nullptr || activity == nullptr || env->PushLocalFrame(16) != 0) return;
    const auto works = [env] {
        if (!env->ExceptionCheck()) return true;
        env->ExceptionClear();
        return false;
    };
    // Its own loader: FindClass on this thread may only know the classes of the system.
    const jmethodID getLoader = env->GetMethodID(env->FindClass("java/lang/Class"), "getClassLoader", "()Ljava/lang/ClassLoader;");
    const jobject loader = env->CallObjectMethod(env->GetObjectClass(activity), getLoader);
    if (works() && loader != nullptr) {
        const jmethodID load = env->GetMethodID(env->FindClass("java/lang/ClassLoader"), "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
        const auto cover = static_cast<jclass>(env->CallObjectMethod(loader, load, env->NewStringUTF("io.nativeforge.runtime.template.SplashCover")));
        if (works() && cover != nullptr) {
            const jmethodID hide = env->GetStaticMethodID(cover, "hide", "()V");
            if (works() && hide != nullptr) env->CallStaticVoidMethod(cover, hide);
        }
    }
    works();
    env->PopLocalFrame(nullptr);
    env->DeleteLocalRef(activity);
}
#else
void endSplash() {}
#endif

}  // namespace kortavo::platform
