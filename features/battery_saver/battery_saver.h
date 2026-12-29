#pragma once

namespace battery_saver {

/** Whether the picture is to be drawn smaller now. */
bool IsSaving();

/** Whether no pictures are to be made between the game's: while it saves, and on a phone that gets hot. */
bool IsPlain();

/** Whether the computer runs on its battery; false where that can't be asked. */
bool IsOnBattery();

/** How full the battery is, 0 to 100; -1 without one, or where that can't be asked. */
int GetBatteryPercent();

}  // namespace battery_saver
