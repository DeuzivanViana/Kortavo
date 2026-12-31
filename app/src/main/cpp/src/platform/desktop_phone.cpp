// A computer standing in for the phone, to work on the program without one.
#ifndef __ANDROID__

#include <filesystem>
#include <memory>

#include "base/files.h"
#include "platform/desktop_gallery.h"
#include "platform/sdl_phone.h"

namespace kortavo::platform {
namespace {

class DesktopPhone final : public SdlPhone {
public:
    using SdlPhone::SdlPhone;

    Status publish(const std::string& path, Progress& progress, std::string& place) override {
        const char* videos = SDL_GetUserFolder(path.ends_with(".png") ? SDL_FOLDER_PICTURES : SDL_FOLDER_VIDEOS);
        if (videos == nullptr) return Status::failure("There is no folder for videos");
        std::error_code error;
        std::filesystem::create_directories(videos, error);
        place = videos;
        return copy(path, files::freePath(videos, files::nameOf(path)), progress);
    }

    Status saveAs(const std::string& path) override { return Status::failure("It is at " + path); }
    Status share(const std::string&) override { return Status::failure("Sharing needs a phone"); }
    studio::Gallery* gallery() override { return &gallery_; }
    void tick() override {}
    Status download(const std::string& address, const std::string& path, Progress& progress) override {
        // Without a shell, which would read signs in them as commands.
        const char* const words[] = {"curl", "-fsSL", "--proto", "=https", "--proto-redir", "=https", "-o", path.c_str(), "--", address.c_str(), nullptr};
        const std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> curl(SDL_CreateProcess(words, false), SDL_DestroyProcess);
        if (!curl) return Status::failure("curl is not installed");
        int result = 0;
        while (!SDL_WaitProcess(curl.get(), false, &result)) {
            if (progress.cancelled()) {
                SDL_KillProcess(curl.get(), true);
                SDL_WaitProcess(curl.get(), true, &result);
                return Status::cancelled();
            }
            SDL_Delay(50);
        }
        return result == 0 ? Status::success() : Status::failure("It could not be downloaded");
    }

private:
    DesktopGallery gallery_;
};

}  // namespace

std::unique_ptr<SdlPhone> makePhone(SDL_Window* window, Mailbox& mailbox) { return std::make_unique<DesktopPhone>(window, mailbox); }

}  // namespace kortavo::platform

#endif
