// The classes of the app around the program, from C++. Only for Android.
#pragma once

#ifdef __ANDROID__
#include <jni.h>

#include <string>
#include <vector>

namespace kortavo::platform {

// One of io.nativeforge.runtime.template, whose static functions can be called from any thread. Run by NativeForge
// itself, the program is in an app without these classes, and that is fine: then nothing happens. Texts go as UTF-8
// bytes, since a Java string from C++ cannot hold everything people write.
class AndroidClass {
public:
    explicit AndroidClass(const char* name);
    AndroidClass(const AndroidClass&) = delete;
    AndroidClass& operator=(const AndroidClass&) = delete;

    bool exists() const { return class_ != nullptr; }
    void call(const char* function) const;
    void call(const char* function, const std::string& text, int number) const;
    void call(const char* function, const std::string& first, const std::string& second) const;
    // Of a function that returns an array of byte arrays, or null.
    std::vector<std::string> texts(const char* function) const;
    // Of a function that takes a text and returns one as a byte array, or null.
    std::string text(const char* function, const std::string& about) const;

private:
    void run(const char* function, const char* signature, const std::string* first, const std::string* second, int number) const;

    jclass class_ = nullptr;  // for as long as the program runs
};

}  // namespace kortavo::platform
#endif
