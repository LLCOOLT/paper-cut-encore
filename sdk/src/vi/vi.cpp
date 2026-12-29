// nn::vi: there is one window, which the graphics layer owns; the game only needs something to hand on.

#include "nn/vi/vi_Api.h"

#include <string.h>

namespace nn {
namespace vi {
namespace {

char s_Display;
char s_Layer;

Result Success() {
    Result result;
    memset(&result, 0, sizeof(result));
    return result;
}

}  // namespace

void Initialize() {}

Result OpenDefaultDisplay(Display** outDisplay) {
    *outDisplay = reinterpret_cast<Display*>(&s_Display);
    return Success();
}

Result CreateLayer(Layer** outLayer, Display*) {
    *outLayer = reinterpret_cast<Layer*>(&s_Layer);
    return Success();
}

}  // namespace vi
}  // namespace nn
