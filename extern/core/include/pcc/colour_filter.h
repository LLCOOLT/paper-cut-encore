#pragma once
// Shared colour-blind correction ("daltonization") 3x3 matrix generator.
// Based on Fidaner, Lin and Ozguven, "Analysis of Color Blindness" (Stanford, 1999).

namespace pcc {
namespace colour_filter {

enum Kind {
    KIND_OFF = 0,
    KIND_PROTANOPIA = 1,
    KIND_DEUTERANOPIA = 2,
    KIND_TRITANOPIA = 3,
};

/** Writes a row-major 3x3 RGB correction matrix into `out9` for the given `kind` and `strength` (0..100).
 *  Returns false if no correction is needed (KIND_OFF, invalid kind, or strength <= 0). */
bool ComputeMatrix(int kind, int strengthPercent, float out9[9]);

}  // namespace colour_filter
}  // namespace pcc
