#pragma once

namespace pce {
namespace save_backups {

/** A dated copy of the file `slot` (0 to 3) as it is on the disk, whatever the player's choice of copies is: something is about to go over it. */
void KeepNow(int slot);

}  // namespace save_backups
}  // namespace pce
