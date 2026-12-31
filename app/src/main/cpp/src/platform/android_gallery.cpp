#include "platform/android_gallery.h"

#ifdef __ANDROID__

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <string_view>

#include "base/text.h"
#include "platform/own_class.h"

namespace kortavo::platform {
namespace {

using studio::GalleryAccess;
using studio::GalleryItem;

constexpr char kField = '\x1F', kRecord = '\x1E';

// Java for one call, on whatever thread: what it makes there is let go at the end.
class Java {
public:
    Java() : env_(static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv())) {
        if (env_ != nullptr && env_->PushLocalFrame(8) != 0) {
            worked(env_);
            env_ = nullptr;
        }
    }
    ~Java() {
        if (env_ == nullptr) return;
        worked(env_);
        env_->PopLocalFrame(nullptr);
    }
    Java(const Java&) = delete;
    Java& operator=(const Java&) = delete;

    explicit operator bool() const { return env_ != nullptr; }
    JNIEnv* operator->() const { return env_; }

    std::string bytes(jobject array) const {
        if (!worked(env_) || array == nullptr) return {};
        const auto from = static_cast<jbyteArray>(array);
        std::string bytes(static_cast<size_t>(env_->GetArrayLength(from)), '\0');
        env_->GetByteArrayRegion(from, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte*>(bytes.data()));
        return bytes;
    }

private:
    JNIEnv* env_;
};

std::string_view cut(std::string_view& rest, char end) {
    const size_t at = std::min(rest.find(end), rest.size());
    const std::string_view part = rest.substr(0, at);
    rest.remove_prefix(std::min(at + 1, rest.size()));
    return part;
}

}  // namespace

std::unique_ptr<AndroidGallery> AndroidGallery::create() {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto* activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env == nullptr || activity == nullptr || env->PushLocalFrame(16) != 0) return nullptr;
    std::unique_ptr<AndroidGallery> gallery;
    if (const jclass own = ownClass(env, activity, "PhoneGallery"); own != nullptr) gallery.reset(new AndroidGallery(env, activity, own));
    const bool isWhole = worked(env);
    env->PopLocalFrame(nullptr);
    env->DeleteLocalRef(activity);
    return isWhole ? std::move(gallery) : nullptr;
}

AndroidGallery::AndroidGallery(JNIEnv* env, jobject activity, jclass own) : activity_(env->NewGlobalRef(activity)), class_(static_cast<jclass>(env->NewGlobalRef(own))) {
    // After one that is missing nothing more may be asked.
    const auto method = [&](const char* name, const char* type) { return env->ExceptionCheck() ? nullptr : env->GetStaticMethodID(class_, name, type); };
    access_ = method("access", "(Landroid/content/Context;)I");
    ask_ = method("ask", "(Landroid/app/Activity;)V");
    list_ = method("list", "(Landroid/content/Context;)[B");
    picture_ = method("picture", "(Landroid/content/Context;Ljava/lang/String;I)[B");
    convert_ = method("convert", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Z");
}

AndroidGallery::~AndroidGallery() {
    const Java java;
    if (!java) return;
    java->DeleteGlobalRef(activity_);
    java->DeleteGlobalRef(class_);
}

GalleryAccess AndroidGallery::access() const {
    const Java java;
    if (!java) return GalleryAccess::None;
    const jint access = java->CallStaticIntMethod(class_, access_, activity_);
    return java->ExceptionCheck() || access == 0 ? GalleryAccess::None : access == 1 ? GalleryAccess::Some : GalleryAccess::All;
}

void AndroidGallery::ask() {
    if (const Java java; java) java->CallStaticVoidMethod(class_, ask_, activity_);
}

std::vector<GalleryItem> AndroidGallery::list() {
    const Java java;
    if (!java) return {};
    const std::string all = java.bytes(java->CallStaticObjectMethod(class_, list_, activity_));
    std::vector<GalleryItem> items;
    items.reserve(static_cast<size_t>(std::count(all.begin(), all.end(), kRecord)));
    for (std::string_view rest = all; !rest.empty();) {
        std::string_view record = cut(rest, kRecord);
        GalleryItem item;
        item.source = cut(record, kField);
        item.isVideo = cut(record, kField) == "v";
        item.duration = std::strtoll(std::string(cut(record, kField)).c_str(), nullptr, 10) * (kSecond / 1000);
        item.album = validUtf8(std::string(cut(record, kField)));
        item.name = validUtf8(std::string(record));
        items.push_back(std::move(item));
    }
    return items;
}

Pixels AndroidGallery::picture(const GalleryItem& item, int side) {
    const Java java;
    if (!java) return {};
    const std::string bytes = java.bytes(java->CallStaticObjectMethod(class_, picture_, activity_, java->NewStringUTF(item.source.c_str()), static_cast<jint>(side)));
    Pixels pixels = Pixels::blank(side, side);
    if (bytes.size() != pixels.rgba.size()) return {};
    std::copy(bytes.begin(), bytes.end(), pixels.rgba.begin());
    return pixels;
}

bool AndroidGallery::convert(const std::string& source, const std::string& path) {
    const Java java;
    if (!java) return false;
    const jboolean done = java->CallStaticBooleanMethod(class_, convert_, activity_, java->NewStringUTF(source.c_str()), java->NewStringUTF(path.c_str()));
    return !java->ExceptionCheck() && done == JNI_TRUE;
}

}  // namespace kortavo::platform

#endif
