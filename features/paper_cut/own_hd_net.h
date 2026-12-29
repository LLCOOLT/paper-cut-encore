#pragma once
// Paper Cut's network for HD textures (hd/hd_core.h: realesr-animevideov3) on the processor, fast enough to work in the background of a
// running game. The same sums as hd::runCpu; only their order is another one.

#include "hd/hd_core.h"

namespace linked {

/** The network's picture of `rgb`, four times as large, made in pieces so that a large one needs no more memory. `mayGoOn` false: it stops, and the picture is empty. */
hd::Image RunNetwork(const hd::Weights& weights, const hd::Image& rgb, bool (*mayGoOn)());

/** The thread that calls this works only when nothing else has to. */
void StepBack();

}  // namespace linked
