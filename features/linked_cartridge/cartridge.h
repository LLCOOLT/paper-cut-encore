#pragma once
// Linking a cartridge game: the player points at a file made from their own cartridge, and it is read on their
// computer while the game runs. Nothing of it comes with the program, is uploaded, or is written anywhere.
//
//     bytes.h        checked reads
//     cartridge.h    the file: its byte order, which release it is, its packed parts, audio metadata, messages & tables
//     sprites.h      the paper sprites in it: pictures, colours, animations
//     save_reader.h  N64 save reader (.fla/.flash/.srm/.sra/.eep/.sav) & Rowf's parcel badge mapping
//     active.h       runtime singleton snapshot + cached RGBA sprite/icon extraction for other features
//
// These files know nothing of this game, so that both ports can use them. They are tested with invented data
// (tests/linked_cartridge): no cartridge file is needed for that, and none belongs in the repository.
//
// A file is taken only if its SHA-1 is that of a known release. Where the parts lie differs between releases and is
// written down in a table; what is found there is still checked, as a table can be wrong.

#include <stdint.h>
#include <string>
#include <vector>

#include "bytes.h"

namespace pce {
namespace cartridge {

struct Picture;

/** The order a copying device left the bytes in. */
enum ByteOrder {
    ORDER_UNKNOWN,
    ORDER_BIG,       // as in the cartridge (.z64)
    ORDER_SWAPPED,   // two bytes swapped (.v64)
    ORDER_LITTLE,    // four bytes turned round (.n64)
};
ByteOrder FindByteOrder(const View& file);

/** Puts the bytes in the cartridge's order. False: this isn't a cartridge file; it is left as it was. */
bool MakeBigEndian(Bytes* file);

/** The SHA-1 of the bytes as 40 small hexadecimal digits. */
std::string GetSha1(const View& data);

struct Release {
    const char* name;     // as the player knows it
    const char* sha1;     // of the unchanged file in the cartridge's byte order
    char region;          // the last letter of the game code in the header
    size_t sprites;       // where the sprite section begins
    size_t messages[4][2] = {};  // [lang: 0=en/jp, 1=de, 2=fr, 3=es] start, end
    size_t audioStart = 0;       // SBN audio archive start
    size_t audioEnd = 0;         // SBN audio archive end
    size_t iconsStart = 0;       // item/badge CI4 icon archive start
    size_t iconsSize = 0;        // item/badge CI4 icon archive size
};
/** The release with this SHA-1, or null. */
const Release* FindRelease(const std::string& sha1);
/** The release with this name (Release::name), or null. */
const Release* FindReleaseByName(const std::string& name);
/** The release the header claims to be, or null: only to say in a refusal that a file is a changed copy. */
const Release* FindClaimedRelease(const View& file);

/**
 * Unpacks a "Yay0" part. False, with `out` empty, when it is damaged or larger than `limit` bytes.
 * The format: after the head a row of bits; 1 copies a byte, 0 repeats earlier bytes.
 */
bool Unpack(const View& packed, Bytes* out, size_t limit = 4 << 20);

/** Whether the text is well formed UTF-8. Making a path of one that isn't ends the program. */
bool IsUtf8(const std::string& text);

/** Metadata parsed safely from the ROM's SBN audio archive (no copyrighted audio data bundled). */
struct SoundbankInfo {
    bool valid = false;
    uint32_t sbnSize = 0;
    uint32_t fileCount = 0;
    uint32_t bankEntryCount = 0;
    uint32_t songCount = 0;
    uint32_t extraCount = 0;
    uint32_t sefSize = 0;
    std::vector<uint16_t> songBgmIndices;
};

/** Parsed record of PM64's table of moves (20 bytes each, big-endian). */
struct MoveRecord {
    uint32_t nameMsg = 0;
    uint32_t flags = 0;
    uint32_t shortDescMsg = 0;
    uint32_t fullDescMsg = 0;
    int8_t category = 0;
    int8_t costFp = 0;
    int8_t costBp = 0;
    int8_t costSp = 0;
};

/** Parsed record of PM64's table of items (32 bytes each, big-endian). */
struct ItemRecord {
    uint32_t nameMsg = 0;
    int16_t sellValue = 0;
    uint32_t fullDescMsg = 0;
    uint32_t shortDescMsg = 0;
    int16_t typeFlags = 0;
    uint8_t moveId = 0;
    int8_t potencyA = 0;
    int8_t potencyB = 0;
};

/** Why a file was refused. */
enum LinkError {
    LINK_OK,
    LINK_NOT_READABLE,
    LINK_NOT_A_CARTRIDGE,
    LINK_CHANGED_COPY,    // the header is a known game's, the contents are not
    LINK_UNKNOWN_GAME,
    LINK_DAMAGED,         // a known release, but a part is not where it should be
};

/** A linked file, kept in memory. */
class Cartridge {
public:
    /** Reads and checks the file. After an error nothing is linked. */
    LinkError Open(const std::string& path);
    /** The same with bytes that are in memory already. */
    LinkError Open(Bytes&& file);
    void Close();
    bool IsOpen() const { return m_Release != nullptr; }
    const Release* GetRelease() const { return m_Release; }
    /** Full big-endian ROM bytes; empty when nothing is linked. */
    View GetRaw() const;
    /** The sprite section; empty when nothing is linked. */
    View GetSprites() const;
    /** The message archive for `lang` (0=en/jp, 1=de, 2=fr, 3=es); empty if unavailable. */
    View GetMessages(int lang = 0) const;
    /** The SBN audio archive; empty if unavailable. */
    View GetAudioSbn() const;
    /** The item/badge CI4 icon archive; empty if unavailable. */
    View GetIcons() const;
    /** The table of moves (located lazily via signature scan); empty if not found. */
    View GetMoves() const;
    /** The table of items (located lazily via signature scan); empty if not found. */
    View GetItems() const;

    /** Decodes a 32x32 CI4 icon from the icon archive (`paletteVariant` 0 or 1 for badge pairs). */
    bool GetIconPicture(uint32_t offset, int paletteVariant, Picture* out) const;
    /** Reads SBN/INIT/SEF metadata safely from GetAudioSbn(). */
    bool GetSoundbankInfo(SoundbankInfo* out) const;
    /** Decodes a single PM64 Latin/ASCII message to UTF-8. False if unavailable or unsupported encoding. */
    bool ReadMessageUtf8(uint32_t msgId, int lang, std::string* out) const;
    /** Reads entry `index` of the table of moves / items. */
    bool GetMoveRecord(int index, MoveRecord* out) const;
    bool GetItemRecord(int index, ItemRecord* out) const;

private:
    Bytes m_File;
    const Release* m_Release = nullptr;
    mutable bool m_ScannedMoves = false;
    mutable size_t m_MovesOffset = 0;
    mutable size_t m_MovesSize = 0;
    mutable bool m_ScannedItems = false;
    mutable size_t m_ItemsOffset = 0;
    mutable size_t m_ItemsSize = 0;
};

}  // namespace cartridge
}  // namespace pce
