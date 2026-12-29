#pragma once
// The name of a place as one comes to it (features/paper_cut/world_banners.cpp).

#if ENCORE

/** Whether the small sign may come up: Paper Cut's setting has another way or none for it. */
bool pce_ShowsPlaceSign();
/** The name `label` of a place is about to come up as the small sign; true when the big banner shows it instead. */
bool pce_ShowPlaceBanner(const char* label);

#endif
