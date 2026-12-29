#pragma once
// Newer versions of the program (pcc/update.h looks for them, downloads them and puts them in place).

#include "pcc/update.h"

namespace pce {
namespace updates {

/** What pcc/update.h has to know of this program, and of where it is installed. */
pcc::update::Program GetProgram();
pcc::update::Install GetInstall();

}  // namespace updates
}  // namespace pce
