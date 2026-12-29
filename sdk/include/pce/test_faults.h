#pragma once
// Faults that a test makes, since a full disk and a computer without memory can't be had otherwise. Off for every player.

namespace pce {
namespace files {

/** From now on the program's own folder takes nothing more, as on a full disk. */
void SetTestDiskFull(bool isFull);
bool IsTestDiskFull();

}  // namespace files
namespace gfx {

/** From now on there is no memory for a picture of the screen. */
void SetTestNoMemory(bool isNone);

}  // namespace gfx
}  // namespace pce
