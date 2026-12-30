#include "ui/screen.h"

namespace kortavo::ui {

void offerPackage(Host& host, const Status& status, const std::string& path) {
    if (!status.ok()) {
        if (!status.wasCancelled()) host.say(status.message());
        return;
    }
    const auto tell = [&host](const Status& result) {
        if (!result.ok()) host.say(result.message());
    };
    host.ask(Dialog::menu("The project is one file now", {{"Share", Icon::Share, [&host, path, tell] { tell(host.tools().phone.share(path)); }},
                                                          {"Save to a folder", Icon::Save, [&host, path, tell] { tell(host.tools().phone.saveAs(path)); }}}));
}

}  // namespace kortavo::ui
