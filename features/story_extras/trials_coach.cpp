// The Toad under Rogueport who offers the mode of the field trials.
#include "encore/features.h"
#include "framework/mode.h"
#include "pages/pages.h"
#include "story_extras/people.h"

namespace pce {
namespace {

bool IsWanted() { return pce_GetOption("story_extras.field_trials") != 0 && people::IsStoryAt("STG1_17"); }

void Talk() {
    pages::Page page;
    page.text = [] { return pages::GetText("FIELD_TRIALS_ABOUT"); };
    page.rows = [] {
        return std::vector<pages::Row>{{pages::GetText("FIELD_TRIALS_TITLE"), [] {
                                            pages::CloseAll();
                                            features::RequestMode("field_trials");
                                        }}};
    };
    pages::Open(page);
}

// Near the pipe from Rogueport, where everybody comes by.
const people::Register s_Coach({"people_coach", "キノピオ", "tik_01", 9.0f, 0.0f, 11.0f, 270.0f, IsWanted, Talk});

}  // namespace
}  // namespace pce
