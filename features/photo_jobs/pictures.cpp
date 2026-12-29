#include "pictures.h"

#include <time.h>

#include <filesystem>
#include <system_error>

#include "pce/files.h"
#include "pce/gfx.h"

namespace pce {
namespace photo_jobs {

std::string GetFolder(const std::string& name) {
    const std::filesystem::path path = std::filesystem::u8path(files::GetSaveDirectory()) / name;
    std::error_code error;
    std::filesystem::create_directories(path, error);
    return path.u8string();
}

std::string Take(const std::string& folder, const std::string& prefix) {
    char date[32];
    const time_t now = time(nullptr);
    strftime(date, sizeof(date), "_%Y%m%d_%H%M%S", localtime(&now));
    const std::string path = GetFolder(folder) + "/" + prefix + date + ".png";
    return gfx::SaveScreenshot(path) ? path : "";
}

}  // namespace photo_jobs
}  // namespace pce
