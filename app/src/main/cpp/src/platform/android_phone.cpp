// The phone through NativeForge's android-bridge library: see the headers in <nf/>.
#ifdef __ANDROID__

#include <nf/android.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>

#include "base/files.h"
#include "base/text.h"
#include "platform/android_class.h"
#include "platform/android_gallery.h"
#include "platform/sdl_phone.h"

namespace kortavo::platform {
namespace {

constexpr int kSaveRequest = 1, kNotifyRequest = 2, kWorkNotice = 1;
constexpr char kGallery[] = "Kortavo";

// Photos that Android can read, and the program cannot.
bool isForThePhoneOnly(const std::string& path) {
    std::string ending = path.substr(std::min(path.find_last_of('.'), path.size()));
    std::transform(ending.begin(), ending.end(), ending.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ending == ".heic" || ending == ".heif" || ending == ".avif";
}

const char* typeOf(const std::string& path) {
    if (path.ends_with(".mp4")) return "video/mp4";
    if (path.ends_with(".png")) return "image/png";
    if (path.ends_with(".vtt")) return "text/vtt";
    if (path.ends_with(".srt")) return "application/x-subrip";
    return "application/octet-stream";
}

Status statusOf(nf_result result, const char* problem) { return result == NF_OK || result == NF_CANCELLED ? Status::success() : Status::failure(problem); }

class AndroidPhone final : public SdlPhone {
public:
    using SdlPhone::SdlPhone;

    studio::Gallery* gallery() override { return gallery_.get(); }
    Status copy(const std::string& source, const std::string& path, Progress& progress) override {
        if (gallery_ && isForThePhoneOnly(path) && gallery_->convert(source, path)) return Status::success();
        return SdlPhone::copy(source, path, progress);
    }

    Status publish(const std::string& path, Progress& progress, std::string& place) override {
        const std::vector<nf::storage::Volume> volumes = nf::storage::volumes();
        const std::string root = volumes.empty() ? "/storage/emulated/0" : volumes.front().path;
        const std::string shelf = path.ends_with(".png") ? "Pictures" : "Movies";
        const std::string folder = files::join(files::join(root, shelf), kGallery);
        // From Android 11 on, and before 10 with the storage permission, apps may add files of their own there.
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        const std::string target = files::freePath(folder, files::nameOf(path));
        if (const Status status = copy(path, target, progress); !status.ok()) {
            std::remove(target.c_str());
            return status;
        }
        nf::storage::scan(target);
        place = shelf + "/" + kGallery;
        return Status::success();
    }

    Status saveAs(const std::string& path) override { return statusOf(nf::files::save(kSaveRequest, path, typeOf(path), files::nameOf(path).c_str()), "This phone cannot save files"); }
    Status share(const std::string& path) override { return statusOf(nf::shareFile(path, typeOf(path)), "No installed app takes this file"); }
    Status download(const std::string& address, const std::string& path, Progress& progress) override {
        const nf_result result = nf::net::download(address, path, [&progress](int64_t done, int64_t total) {
            progress.count(done, total, Progress::Unit::Bytes);
            return !progress.cancelled();
        });
        if (result == NF_CANCELLED) return Status::cancelled();
        if (result == NF_UNAVAILABLE) return Status::failure("This version of NativeForge cannot download: update it, or use the browser");
        return result == NF_OK ? Status::success() : Status::failure("The download did not work. Is there a network, and room for it?");
    }
    void showSystemBars(bool shown, Color behind) override { nf::device::systemBars(shown, static_cast<uint32_t>(behind.r << 16 | behind.g << 8 | behind.b)); }
    void tick() override { nf::haptics::play(NF_HAPTIC_TICK); }
    void update() override {
        // Where a file was saved to is told by the system itself; the answers only have to leave the queue.
        while (nf::poll()) {}
    }
    int keyboardHeight() const override { return nf::device::keyboardHeight(); }

    std::vector<studio::PickedFile> handedOver() override {
        const std::vector<std::string> texts = shared_.texts("take");  // an address and a name for each
        std::vector<studio::PickedFile> files;
        for (size_t i = 0; i + 1 < texts.size(); i += 2) files.push_back({texts[i], validUtf8(texts[i + 1])});
        return files;
    }
    void askToNotify() override {
        if (nf::notify::status() == NF_NO_PERMISSION) nf::notify::request(kNotifyRequest);
    }
    // Inside of NativeForge there is only a notification, and nothing that keeps the work alive.
    void showWork(const std::string& title, int percent) override {
        if (notice_.exists()) notice_.call("show", title, percent);
        else nf::notify::progress(kWorkNotice, title, std::to_string(percent) + " %", percent);
    }
    void endWork(const std::string& title, const std::string& text) override {
        if (notice_.exists()) return notice_.call("end", title, text);
        if (title.empty()) nf::notify::cancel(kWorkNotice);
        else nf::notify::show(kWorkNotice, title, text);
    }

protected:
    // The address of a file often has only a number, and a model needs the names of its pictures.
    std::string nameOf(const std::string& source) const override {
        const std::string name = source.starts_with("content:") ? validUtf8(shared_.text("name", source)) : "";
        return name.empty() ? SdlPhone::nameOf(source) : name;
    }

private:
    const AndroidClass shared_{"SharedMedia"}, notice_{"WorkNotice"};
    std::unique_ptr<AndroidGallery> gallery_ = AndroidGallery::create();
};

}  // namespace

std::unique_ptr<SdlPhone> makePhone(SDL_Window* window, Mailbox& mailbox) { return std::make_unique<AndroidPhone>(window, mailbox); }

}  // namespace kortavo::platform

#endif
