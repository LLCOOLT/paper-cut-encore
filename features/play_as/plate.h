#pragma once
// The plate of the Badge Points that a level brings: Mario's head stands out of its coin, carved into the model. For the others the
// coin is made even as the model is read, and their head is painted on it (faces.cpp).

namespace pce {
namespace plate {

const char* const NAME = "Mobj_StgLvUpPlateC_btl";

/** The coin of the plate that was read last is even, so that a head can be painted on it. */
bool IsEven();

// The coin on the picture that both its sides show, and on the two pictures of its light and shadow, as parts of their size.
const float FACE_X = 0.502f, FACE_Y = 0.497f, FACE_SCALE = 0.19882f;  // a unit of the model
const float LIGHT_X[2] = {0.14277f, 0.8607f}, LIGHT_Y[2] = {0.13594f, 0.13685f}, LIGHT_SCALE = 0.05442f;
const float RADIUS = 2.13f;  // of the even part, in the model's units

}  // namespace plate
}  // namespace pce
