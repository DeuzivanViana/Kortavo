#ifdef __ANDROID__
#include "platform/android_class.h"

#include <SDL3/SDL.h>

#include "platform/own_class.h"

namespace kortavo::platform {
namespace {

constexpr int kLocals = 16;

JNIEnv* environment() { return static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv()); }

jbyteArray bytesOf(JNIEnv* env, const std::string& text) {
    const auto size = static_cast<jsize>(text.size());
    jbyteArray bytes = env->NewByteArray(size);
    if (bytes != nullptr) env->SetByteArrayRegion(bytes, 0, size, reinterpret_cast<const jbyte*>(text.data()));
    return bytes;
}

std::string textOf(JNIEnv* env, jbyteArray bytes) {
    if (bytes == nullptr) return {};
    std::string text(static_cast<size_t>(env->GetArrayLength(bytes)), '\0');
    env->GetByteArrayRegion(bytes, 0, static_cast<jsize>(text.size()), reinterpret_cast<jbyte*>(text.data()));
    return text;
}

}  // namespace

AndroidClass::AndroidClass(const char* name) {
    JNIEnv* const env = environment();
    if (env == nullptr || env->PushLocalFrame(kLocals) != 0) return;
    if (const auto activity = static_cast<jobject>(SDL_GetAndroidActivity()); activity != nullptr) {
        if (const jclass found = ownClass(env, activity, name); found != nullptr) class_ = static_cast<jclass>(env->NewGlobalRef(found));
        env->DeleteLocalRef(activity);
    }
    worked(env);
    env->PopLocalFrame(nullptr);
}

void AndroidClass::run(const char* function, const char* signature, const std::string* first, const std::string* second, int number) const {
    JNIEnv* const env = environment();
    if (class_ == nullptr || env == nullptr || env->PushLocalFrame(kLocals) != 0) return;
    const jmethodID method = env->GetStaticMethodID(class_, function, signature);
    if (worked(env) && method != nullptr) {
        jvalue arguments[2] = {};
        if (first != nullptr) arguments[0].l = bytesOf(env, *first);
        if (second != nullptr) arguments[1].l = bytesOf(env, *second);
        else arguments[1].i = number;
        if (worked(env)) env->CallStaticVoidMethodA(class_, method, arguments);
    }
    worked(env);
    env->PopLocalFrame(nullptr);
}

void AndroidClass::call(const char* function) const { run(function, "()V", nullptr, nullptr, 0); }
void AndroidClass::call(const char* function, const std::string& text, int number) const { run(function, "([BI)V", &text, nullptr, number); }
void AndroidClass::call(const char* function, const std::string& first, const std::string& second) const { run(function, "([B[B)V", &first, &second, 0); }

std::string AndroidClass::text(const char* function, const std::string& about) const {
    JNIEnv* const env = environment();
    if (class_ == nullptr || env == nullptr || env->PushLocalFrame(kLocals) != 0) return {};
    std::string answer;
    const jmethodID method = env->GetStaticMethodID(class_, function, "([B)[B");
    if (worked(env) && method != nullptr) {
        jvalue argument{};
        argument.l = bytesOf(env, about);
        const auto bytes = worked(env) ? static_cast<jbyteArray>(env->CallStaticObjectMethodA(class_, method, &argument)) : nullptr;
        if (worked(env)) answer = textOf(env, bytes);
    }
    worked(env);
    env->PopLocalFrame(nullptr);
    return answer;
}

std::vector<std::string> AndroidClass::texts(const char* function) const {
    std::vector<std::string> all;
    JNIEnv* const env = environment();
    if (class_ == nullptr || env == nullptr || env->PushLocalFrame(kLocals) != 0) return all;
    const jmethodID method = env->GetStaticMethodID(class_, function, "()[[B");
    if (worked(env) && method != nullptr) {
        const auto found = static_cast<jobjectArray>(env->CallStaticObjectMethod(class_, method));
        const jsize count = worked(env) && found != nullptr ? env->GetArrayLength(found) : 0;
        for (jsize i = 0; i < count; i++) {
            const auto bytes = static_cast<jbyteArray>(env->GetObjectArrayElement(found, i));
            all.push_back(textOf(env, bytes));
            env->DeleteLocalRef(bytes);
        }
    }
    worked(env);
    env->PopLocalFrame(nullptr);
    return all;
}

}  // namespace kortavo::platform
#endif
