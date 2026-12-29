#pragma once
// Paper Cut's open world (features/paper_cut/world_open.cpp): in a file that was begun as one, every chapter has its own
// story, and a room sees the story of its chapter. In any other file each of these leaves things as they are.

#include "types.h"

namespace wld {
namespace fld {
namespace maplink {
class LinkNode;
}
}  // namespace fld
}  // namespace wld

/** Whether the file in play is an open world's. */
bool pce_IsOpenWorld();
/** Whether the file has been at the story event `name` or is past it; in an open world by the chapter the event is in. */
bool pce_HasStoryReached(const char* name);
/** The chapter of the room Mario is in, whose story it reads; 0 for Rogueport's own and the prologue. */
s32 pce_GetOpenChapter();

/** How a room's script compares the story with a step of it. */
enum pce_StoryQuestion {
    PCE_STORY_BEFORE,  // is it before the step?
    PCE_STORY_AT,      // is it at the step?
    PCE_STORY_PAST,    // is it at the step or past it?
};
/** The number of the story's event as the room Mario is in has it; `own` is the file's. */
s32 pce_GetOpenStory(s32 own);
/** The same for one comparison with the event `step`: a place the story passed untaken is there still. */
s32 pce_GetOpenStoryFor(s32 own, s32 step, pce_StoryQuestion question);
/** The room moves the story on to the event `no`. True: it went to its chapter's own story, or stays as it is. */
bool pce_SetOpenStory(s32 no);

/** Mario leaves the room by `link`: where the file's shuffled ways lead now. */
void pce_OpenExit(wld::fld::maplink::LinkNode* link);

/** The name an item is held and asked for by: keys of one kind are one key. */
const char* pce_GetOpenItem(const char* id);
/** Mario gets `id`. True: it was given in another way (a partner joined, the next boots), and `*got` says whether it was. */
bool pce_GetOpenItemInstead(const char* id, bool* got);
/** A script asks whether Mario has `id`: true when it isn't to see it yet. */
bool pce_HidesOpenItem(const char* id);
/** A lock takes `id`: true when Mario keeps it. */
bool pce_KeepsOpenItem(const char* id);
/** A scene puts `id` into Mario's bag: what it puts there instead in a randomizer's file; null: nothing more. */
const char* pce_TakeSceneItem(const char* id);
/** A partner's hint that names the way of the one story, which an open world hasn't got: only what is about the place he is in stays. */
bool pce_LeavesHintOut(bool hasPlace, bool hasBox);
/** A script gives the Crystal Star of this chapter: true when a seed has another thing in its place. */
bool pce_KeepsStarStone(s32 chapter);
/** The label of a message a script opens: at a chapter's end that of what a seed has in the star's place. */
const char* pce_GetStarLine(const char* label);
/** What a scene that speaks of `id` is going to hand over in its place, or `id`. */
const char* pce_GetSceneItem(const char* id);
/** The player chose the answer `choice` in a script's question; what the script is told. */
s32 pce_AnswerOpenChoice(s32 choice);
/** Mario has a Crystal Star more: his Star Power by how many he has. */
void pce_OpenStarStone();
/** A scene lets a partner join again or sends one away. True for joining: he hasn't been found yet, so not. */
bool pce_KeepsPartnerOut(s32 id);
void pce_PartnerLeaves(s32 id);
