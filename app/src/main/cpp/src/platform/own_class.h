// Classes of the app around the program, written in Kotlin: app/src/main/kotlin.
#pragma once

#ifdef __ANDROID__

#include <jni.h>

namespace kortavo::platform {

// Whether the last call into Java did what it should. What it threw is forgotten.
bool worked(JNIEnv* env);
// One of io.nativeforge.runtime.template. Null in an app without it, as when NativeForge itself runs the program.
jclass ownClass(JNIEnv* env, jobject activity, const char* name);

}  // namespace kortavo::platform

#endif
