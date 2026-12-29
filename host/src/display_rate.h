#pragma once

namespace pce {
namespace host {

/** How often a second the window's display shows a new picture; 0: not known. Any thread; looked up again every few seconds. */
float GetDisplayRate();

}  // namespace host
}  // namespace pce
