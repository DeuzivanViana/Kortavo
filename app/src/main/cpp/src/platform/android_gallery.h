#pragma once

#ifdef __ANDROID__

#include <jni.h>

#include <memory>
#include <string>

#include "studio/gallery.h"

namespace kortavo::platform {

// The gallery of the phone through PhoneGallery.kt.
class AndroidGallery final : public studio::Gallery {
public:
    // Null in an app without that class.
    static std::unique_ptr<AndroidGallery> create();
    ~AndroidGallery() override;
    AndroidGallery(const AndroidGallery&) = delete;
    AndroidGallery& operator=(const AndroidGallery&) = delete;

    studio::GalleryAccess access() const override;
    void ask() override;
    std::vector<studio::GalleryItem> list() override;
    Pixels picture(const studio::GalleryItem& item, int side) override;

    // Writes a photo that only the phone can read as a JPEG. From any thread.
    bool convert(const std::string& source, const std::string& path);

private:
    AndroidGallery(JNIEnv* env, jobject activity, jclass own);

    jobject activity_;
    jclass class_;
    jmethodID access_, ask_, list_, picture_, convert_;
};

}  // namespace kortavo::platform

#endif
