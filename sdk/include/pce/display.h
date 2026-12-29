#pragma once
// How the finished pictures reach the player's screen, and how textures are read: what an options menu changes while the
// game runs. Any thread may call these. Nothing here changes what the game draws by itself.

namespace pce {
namespace gfx {

/**
 * How textures are read that have smaller copies of themselves for the distance. `anisotropy`: 2 to 16 keeps them sharp when
 * they are seen at an angle; 0: as the game asks. `lodBias` below 0 takes larger copies (sharper), above 0 smaller ones.
 * `hasPixels`: up close their pixels show as squares instead of flowing into each other.
 */
void SetTextureSampling(float anisotropy, float lodBias, bool hasPixels);

/** Shows each picture only when the display begins a new turn, after the ones before it. Without: the newest one then. */
void SetVerticalSync(bool isOn);

/** Shows a picture as soon as it is ready, also in the middle of the display's turn: for displays that follow the program. */
void SetVariableRefresh(bool isOn);

/** Waits before a picture is shown instead of after it, so that the time a picture took to make does not move it. */
void SetEvenPacing(bool isOn);

/**
 * High dynamic range: the picture with its white at `whiteNits`, and the brightest parts brighter by `boost` (0.5: by half).
 * Without a display that takes it, the picture stays as it is.
 */
void SetHdr(bool isOn, float whiteNits, float boost);
enum HdrState { HDR_OFF, HDR_ON, HDR_UNAVAILABLE };
/** What became of the last SetHdr, once a picture was shown. */
HdrState GetHdrState();

/**
 * How much wider and higher than 16:9 the picture's content is. The game goes on drawing pictures of 16:9; the window shows
 * them stretched by this, and the drawing of pce/finish.h stays in the middle, unstretched. 1, 1: the game's shape.
 */
void SetStretch(float x, float y);

/**
 * Pictures a second, up to 240; 0: the game's own 30, below 0: as many as the display shows. Those between two of the game's are its
 * own drawing done again with everything part of the way (docs/FRAME_INTERPOLATION.md). The game's are shown a few milliseconds later then.
 */
void SetPictureRate(float rate);
/** The game's next picture gets none before it: something in it must not be seen earlier than the game shows it. */
void HoldPicture();

/** Fills what the window has beside, above and below the picture with a blurred copy of it. Not in high dynamic range. */
void SetBlurredBars(bool isOn);

/** The size of the window's inside at the last picture, false before that. */
bool GetWindowSize(int* width, int* height);
/** For tests without a window: pictures are taken as one of this size would show them, with what is around the game's. 0: none. */
void SetTestWindow(int width, int height);

/** The width of the bar on each side of the picture, as a part of the window's height; 0: there is none. */
float GetSideWidth();

/** The milliseconds the last picture was waited with, which are free time. */
float GetPaceWait();

}  // namespace gfx
}  // namespace pce
