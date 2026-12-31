#include "platform/own_class.h"

#ifdef __ANDROID__

#include <string>

namespace kortavo::platform {

bool worked(JNIEnv* env) {
    if (!env->ExceptionCheck()) return true;
    env->ExceptionClear();
    return false;
}

jclass ownClass(JNIEnv* env, jobject activity, const char* name) {
    // The loader of the app: FindClass on a thread of the program may only know the classes of the system.
    const jmethodID getLoader = env->GetMethodID(env->FindClass("java/lang/Class"), "getClassLoader", "()Ljava/lang/ClassLoader;");
    const jobject loader = env->CallObjectMethod(env->GetObjectClass(activity), getLoader);
    if (!worked(env) || loader == nullptr) return nullptr;
    const jmethodID load = env->GetMethodID(env->FindClass("java/lang/ClassLoader"), "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    const auto found = static_cast<jclass>(env->CallObjectMethod(loader, load, env->NewStringUTF(("io.nativeforge.runtime.template." + std::string(name)).c_str())));
    return worked(env) ? found : nullptr;
}

}  // namespace kortavo::platform

#endif
