#include "platform/egl_context.h"

#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <string_view>
#include <vector>

#include "gl/compositor.h"
#include "platform/text_artist.h"

namespace kortavo::platform {
namespace {

// The displays to look for a context on, the best one first.
std::vector<EGLDisplay> displays() {
    std::vector<EGLDisplay> found{eglGetDisplay(EGL_DEFAULT_DISPLAY)};
#ifndef __ANDROID__
    // The one of a computer without a screen, such as a build server. It also draws where the screen's own cannot.
    found.push_back(eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr));
#endif
    return found;
}

bool drawsWithoutSurface(EGLDisplay display) {
    const char* extensions = eglQueryString(display, EGL_EXTENSIONS);
    return extensions != nullptr && std::string_view(extensions).find("EGL_KHR_surfaceless_context") != std::string_view::npos;
}

// A configuration for OpenGL ES 3 whose surfaces are of the given type, or null; 0 is for no surface at all.
EGLConfig chooseConfig(EGLDisplay display, EGLint surfaceType) {
    constexpr EGLint kRecordable = 0x3142;  // EGL_RECORDABLE_ANDROID
    const bool toWindow = surfaceType == EGL_WINDOW_BIT;
    const EGLint wanted[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, surfaceType, EGL_RED_SIZE, 8,
                             EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, toWindow ? 0 : 8, toWindow ? kRecordable : EGL_NONE, EGL_TRUE, EGL_NONE};
    EGLConfig config = nullptr;
    EGLint found = 0;
    return eglChooseConfig(display, wanted, &config, 1, &found) == EGL_TRUE && found > 0 ? config : nullptr;
}

// A compositor with the text painter it needs.
class Painter final : public render::FramePainter {
public:
    explicit Painter(const storage::UserFonts& fonts) : text_(fonts) {}

    void paint(const render::FramePlan& plan, media::FrameProvider& frames, int width, int height) override { compositor_.paint(plan, frames, width, height); }
    unsigned texture() const override { return compositor_.texture(); }
    void copyTo(unsigned framebuffer, int width, int height) override { compositor_.copyTo(framebuffer, width, height); }
    Pixels copy(int width, int height) override { return compositor_.copy(width, height); }
    const std::vector<render::Outline>& outlines() const override { return compositor_.outlines(); }

private:
    TextArtist text_;
    gl::Compositor compositor_{text_};
};

class Offscreen final : public engine::OffscreenPainter {
public:
    Offscreen(std::unique_ptr<EglContext> context, const storage::UserFonts& fonts) : context_(std::move(context)), painter_(fonts) {}

    Pixels paint(const render::FramePlan& plan, media::FrameProvider& frames, int width, int height) override {
        painter_.paint(plan, frames, width, height);
        return painter_.copy(width, height);
    }

private:
    std::unique_ptr<EglContext> context_;  // destroyed last
    Painter painter_;
};

}  // namespace

std::unique_ptr<EglContext> EglContext::create(EGLNativeWindowType window) {
    for (const EGLDisplay display : displays()) {
        if (display == EGL_NO_DISPLAY || eglInitialize(display, nullptr, nullptr) != EGL_TRUE) continue;
        std::unique_ptr<EglContext> made(new EglContext(display));
        if (made->start(window)) return made;
    }
    return nullptr;
}

bool EglContext::start(EGLNativeWindowType window) {
    eglBindAPI(EGL_OPENGL_ES_API);
    const bool toWindow = window != EGLNativeWindowType{};
    bool hasSurface = true;
    EGLConfig config = chooseConfig(display_, toWindow ? EGL_WINDOW_BIT : EGL_PBUFFER_BIT);
    if (config == nullptr && !toWindow && drawsWithoutSurface(display_)) {
        // Wayland has surfaces for windows only. Framebuffers need none.
        hasSurface = false;
        config = chooseConfig(display_, 0);
    }
    if (config == nullptr) return false;
    const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, version);
    if (context_ == EGL_NO_CONTEXT) return false;
    if (hasSurface) {
        const EGLint tiny[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
        surface_ = toWindow ? eglCreateWindowSurface(display_, config, window, nullptr) : eglCreatePbufferSurface(display_, config, tiny);
        if (surface_ == EGL_NO_SURFACE) return false;
    }
    return eglMakeCurrent(display_, surface_, surface_, context_) == EGL_TRUE;
}

EglContext::~EglContext() {
    // The display itself stays: the window uses it as well.
    if (context_ != EGL_NO_CONTEXT && eglGetCurrentContext() == context_) eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
    if (context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
}

bool EglContext::present(int64_t nanoseconds) const {
#ifdef __ANDROID__
    static const auto setTime = reinterpret_cast<PFNEGLPRESENTATIONTIMEANDROIDPROC>(eglGetProcAddress("eglPresentationTimeANDROID"));
    if (setTime != nullptr) setTime(display_, surface_, nanoseconds);
#else
    (void)nanoseconds;
#endif
    return eglSwapBuffers(display_, surface_) == EGL_TRUE;
}

std::unique_ptr<render::FramePainter> EglGraphics::makePainter() { return std::make_unique<Painter>(fonts_); }

std::unique_ptr<engine::OffscreenPainter> EglGraphics::makeOffscreen() {
    std::unique_ptr<EglContext> context = EglContext::create();
    if (!context) return nullptr;
    return std::make_unique<Offscreen>(std::move(context), fonts_);
}

std::string EglGraphics::name() const {
    const auto* name = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    return name == nullptr ? "" : name;
}

}  // namespace kortavo::platform
