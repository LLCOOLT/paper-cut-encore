#pragma once
// The stage's parts that a game's own waits draw too (core/settings/features/preparing_stage.cpp)
#include <imgui.h>

// a ring of paper dots, the gold one going round (the bar's colours)
void portPaperRing(ImDrawList* dl, ImVec2 c, float ring, float dot, float shadow, float seconds);
// the stage, into the open frame: head; line (a percent or a count, in gold; nullptr none); a paper bar fraction
// full (< 0: none), or a spinner in its place (spin); the note. The stage's foot (below the note) in *bottom
void portStageDraw(float seconds, const char* head, const char* line, float fraction, bool spin, const char* note,
                   float* bottom = nullptr);
