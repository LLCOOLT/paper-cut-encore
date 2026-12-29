#pragma once
// The few file operations that differ per platform. Offsets are explicit so that threads can share a file.

#include <stddef.h>
#include <stdint.h>

#include <filesystem>

namespace pce {
namespace host {

typedef intptr_t File;
const File INVALID_FILE = -1;

File Open(const std::filesystem::path& path, bool write);
/** Creates a new file; fails if it is there already. */
File Create(const std::filesystem::path& path);
void Close(File file);
/** The bytes read (fewer only at the end of the file), or -1. */
int64_t ReadAt(File file, int64_t offset, void* buffer, size_t size);
bool WriteAt(File file, int64_t offset, const void* buffer, size_t size);
int64_t Size(File file);
bool SetSize(File file, int64_t size);
/** Gets the file's data to the disk. */
bool Sync(File file);
/** A rename that is on the disk when it returns. The target must not exist. */
bool Rename(const std::filesystem::path& from, const std::filesystem::path& to);

}  // namespace host
}  // namespace pce
