// The flip of Super Paper Mario round Mario: the black box in which he turns like a card, and the ring of light that runs out from it
// (Paper Cut's pixl_flip3d_spm_pc.c). From the linked disc.
#pragma once

namespace linked {

/** Begins it. False: the disc has no ring, so the view turns at once. */
bool BeginFlipBox();
/** Mario stands edge-on: now the view turns. Once for each flip. */
bool IsFlipDue();
/** From the beginning until the box is gone. */
bool IsFlipBoxOn();
void EndFlipBox();

}  // namespace linked
