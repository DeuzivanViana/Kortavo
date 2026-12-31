#include "platform/splash.h"

#ifdef __ANDROID__
#include "platform/android_class.h"
#endif

namespace kortavo::platform {

#ifdef __ANDROID__
void endSplash() { AndroidClass("SplashCover").call("hide"); }
#else
void endSplash() {}
#endif

}  // namespace kortavo::platform
