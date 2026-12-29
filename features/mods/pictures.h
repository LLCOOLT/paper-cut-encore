#pragma once
// Pictures of mods: .png files, and .dds files with or without compression.

#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "nn/gfx/gfx_Texture.h"
#include "types.h"

namespace pce {
namespace mods {

/** A picture with its smaller sizes, as a graphics card takes them: rows from the top without gaps. */
struct Picture {
    // The game's number for the channels (the high byte of an nn::gfx::ImageFormat); the low byte says how they are read.
    u32 channels = 0;
    u32 width = 0, height = 0;
    u32 blockSize = 1;   // pixels that are packed together, in a row and in a column
    u32 blockBytes = 4;  // and what they take
    std::vector<std::vector<u8>> levels;  // the whole picture, then each half as large
    std::vector<std::vector<std::vector<u8>>> moreLayers;  // the levels of the second layer and those after it
    std::shared_ptr<const std::vector<u8>> tiled;          // all of it in the console's layout (LayOut); the levels are empty then
};

/** Whether a file is called like a picture that can be read. */
bool IsPicture(const std::filesystem::path& file);
/** False: it can't be read; the log says why. */
bool ReadPicture(const std::filesystem::path& file, Picture* picture);

/**
 * Makes a picture from one of the game's as its file is loaded, to be shown in its place; false: it stays. It is asked on the
 * thread that loads. Without a mod's picture for the texture only.
 */
typedef bool (*PictureChange)(const nn::gfx::ResTexture& texture, Picture* picture);
/** Before main: the change for the textures of this name, or of this "file/name". */
void AddPictureChange(const char* texture, PictureChange change);

/**
 * Has pictures for any of the game's textures, by the names of the file and of the texture; false: none for this one. Asked as
 * a file is loaded, on the thread that loads, for textures that neither a mod nor a feature has a picture for.
 */
typedef bool (*PictureSource)(const std::string& file, const nn::gfx::ResTexture& texture, Picture* picture);
void AddPictureSource(PictureSource source);
/** The sources answer otherwise now: every loaded texture is asked for again. On the main thread, between two frames. */
void AskSourcesAgain();
/** The same for these alone, each as "file/texture". */
void AskSourcesAgain(const std::set<std::string>& only);
/** Whether a texture is of colours as they are seen; masks, slopes and the like are read otherwise. */
bool HasColours(const nn::gfx::ResTexture& texture, int* width, int* height);
/** The game's own picture of a texture, or of one of its layers, as it is drawn. False: it is of a kind that can't be read here. */
bool ReadTexture(const nn::gfx::ResTexture& texture, std::vector<u8>* rgba, int* width, int* height, int layer = 0);
/** A texture with what it shows, for a thread: the game may give back its own meanwhile. */
struct TextureCopy {
    alignas(nn::gfx::ResTexture) u8 texture[sizeof(nn::gfx::ResTexture)];
    std::vector<u8> bytes;
    u8* levels[1];
    const nn::gfx::ResTexture& Get() const { return reinterpret_cast<const nn::gfx::ResTexture&>(texture); }
};
/** Quick: nothing is unpacked. For ReadTexture and MakePlainPicture, and the first layer only; null: a kind that can't be read here. */
std::shared_ptr<const TextureCopy> CopyTexture(const nn::gfx::ResTexture& texture);
/** Where a mod's "textures" folder has the picture for a loaded texture, and for no other: "FILE/TEXTURE.png". */
std::string GetPicturePath(const nn::gfx::ResTexture& texture);
/** A picture of these pixels with its smaller sizes, for the place of `texture`. */
Picture MakePlainPicture(std::vector<u8> rgba, int width, int height, const nn::gfx::ResTexture& texture);
/** Brings a picture into the console's layout ahead of time, on any thread, so that showing it takes the game no longer than a copy. */
void LayOut(Picture* picture);

}  // namespace mods
}  // namespace pce
