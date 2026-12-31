#pragma once
// Where the game's files come from: folders, images or .nup files, the first that has a file counts. The ROM mount
// (host_mount.cpp) and pce/rom_files.h look into the same.

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "mount.h"
#include "pce/rom_files.h"

namespace pce {
namespace fs {

class RomLayer {
public:
    virtual ~RomLayer() {}
    virtual bool Find(const std::string& path, bool* isDirectory) = 0;
    /** False: there is no such folder. The entries are added to what is there. */
    virtual bool List(const std::string& path, std::vector<Entry>* entries) = 0;
    /** PathNotFound: it isn't in this one. */
    virtual Error Open(const std::string& path, std::unique_ptr<Node>* node) = 0;
};
typedef std::vector<std::unique_ptr<RomLayer>> RomLayers;

/**
 * The update's, if it is there, before the game's: one for a folder or an image, up to two for a .nup. Empty with
 * `*problem`: the game's can't be used. `waits`: while the card or drive it lies on is gone, whoever reads waits, and the
 * player is asked (pce/lost_files.h).
 */
RomLayers MakeRomLayers(const files::RomSource& source, bool waits, files::RomProblem* problem);

bool FindInLayers(const RomLayers& layers, const std::string& path, bool* isDirectory);
Error OpenInLayers(const RomLayers& layers, const std::string& path, std::unique_ptr<Node>* node);
/** The folder as all of them have it together, by name. */
Error ListLayers(const RomLayers& layers, const std::string& path, std::vector<Entry>* entries);

}  // namespace fs
}  // namespace pce
