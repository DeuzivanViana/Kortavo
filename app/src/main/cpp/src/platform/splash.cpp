#include "platform/splash.h"

#ifdef __ANDROID__
#include <SDL3/SDL.h>

#include "platform/own_class.h"
#endif

namespace kortavo::platform {

#ifdef __ANDROID__
void endSplash() {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto* activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env == nullptr || activity == nullptr || env->PushLocalFrame(16) != 0) return;
    if (const jclass cover = ownClass(env, activity, "SplashCover"); cover != nullptr) {
        const jmethodID hide = env->GetStaticMethodID(cover, "hide", "()V");
        if (worked(env) && hide != nullptr) env->CallStaticVoidMethod(cover, hide);
        worked(env);
    }
    env->PopLocalFrame(nullptr);
    env->DeleteLocalRef(activity);
}
#else
void endSplash() {}
#endif

}  // namespace kortavo::platform
