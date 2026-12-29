// The photo assignments: the reporter and his jobs, the button that takes a picture, and who is in it.
#include <string.h>

#include <filesystem>
#include <list>
#include <string>
#include <system_error>
#include <vector>

#include "achievements/achievements.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "gfx/cam/viewproj.h"
#include "gfx/camera.h"
#include "math/vector.h"
#include "pages/pages.h"
#include "pictures.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "story_extras/people.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace {

using pages::Format;
using pages::GetText;
using pages::Number;
using pages::Page;
using pages::Row;

struct Job {
    std::vector<const char*> kinds;  // how the names of the subjects' kinds begin
    s32 number;                      // at least so many
    const char* area;                // the maps begin with this; null: anywhere
    const char* event;               // offered from here on
    s32 pay;
};
// Each subject is there for good from that event on, in the GameCube version.
const Job JOBS[] = {{{"キノピオ", "キノピコ"}, 2, "gor_", "STG3_00", 20},
                    {{"フランクリ"}, 1, nullptr, "STG1_00", 20},
                    {{"うらない師"}, 1, "tik_", "STG1_00", 20},
                    {{"クリボー", "NPCクリボー"}, 2, "hei_", "STG1_00", 25},
                    {{"ノコノコ", "ノコ村", "ノコリン", "ノコタロウ父"}, 2, "nok_", "STG1_00", 25},
                    {{"プニ族", "ガイド"}, 2, "mri_", "STG3_00", 35},
                    {{"マフィアボス"}, 1, nullptr, "STG3_00", 30},
                    {{"ウスグラ"}, 2, "usu_", "STG5_00", 30},
                    {{"カラス"}, 3, "usu_", "STG5_00", 40},
                    {{"ボム村", "ニトロ", "ペントリット", "スラリー"}, 2, "bom_", "STG7_00", 40}};
const s32 JOB_COUNT = sizeof(JOBS) / sizeof(JOBS[0]);
const s32 PAY_ALL = 100;
const f32 REACH = 110.0f;  // who stands farther from the camera is too small to count

// Ours, in the save: the job that was taken, from 1, and for each whether its picture is taken and paid.
const char CURRENT[] = "GSW_PCE_PHOTO_JOB";
std::string GetFlag(const char* what, s32 job) { return std::string("GSWF_PCE_PHOTO_") + what + "_" + std::to_string(job); }
bool IsSet(const char* what, s32 job) { return pouch::g_Switch->getGswf(GetFlag(what, job).c_str()); }
void Set(const char* what, s32 job) { pouch::g_Switch->setGswf(GetFlag(what, job).c_str(), true); }

s32 CountPaid() {
    s32 count = 0;
    for (s32 job = 0; job < JOB_COUNT; job++) {
        count += IsSet("PAID", job);
    }
    return count;
}
/** The job that was taken and isn't paid, or -1. */
s32 GetCurrent() {
    const s32 job = pouch::g_Switch->getGsw(CURRENT) - 1;
    return job >= 0 && job < JOB_COUNT && !IsSet("PAID", job) ? job : -1;
}
/** The next open job after this one, or -1. */
s32 GetNext(s32 after) {
    for (s32 i = 1; i <= JOB_COUNT; i++) {
        const s32 job = (after + i) % JOB_COUNT;
        if (!IsSet("PAID", job) && people::IsStoryAt(JOBS[job].event)) {
            return job;
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------------------------------------------------
// The picture
// ---------------------------------------------------------------------------------------------------------------------

/** Whether the middle of the character is on the screen, and near. Somebody behind a wall counts as well. */
bool IsInPicture(const wld::chr::Chr& chr) {
    gfx::Camera* camera = ::g_Wld->m_GfxObj->getCamera3d();
    if (camera == nullptr) {
        return false;
    }
    const math::Vec3 middle(chr.m_Position.get_x(), chr.m_Position.get_y() + chr.m_HitHeight * 0.5f, chr.m_Position.get_z());
    math::Vec3 screen(0.0f, 0.0f, 0.0f);
    if (!camera->calcScreenPos(&screen, middle)) {
        return false;
    }
    const math::Vec3 way = middle - math::Vec3(camera->m_View->m_Eye._v);
    const f32 x = way.get_x(), y = way.get_y(), z = way.get_z();
    return screen.get_x() > -1.0f && screen.get_x() < 1.0f && screen.get_y() > -1.0f && screen.get_y() < 1.0f && x * x + y * y + z * z < REACH * REACH;
}

bool IsSubject(const Job& job, const char* kind) {
    for (const char* start : job.kinds) {
        if (kind != nullptr && strncmp(kind, start, strlen(start)) == 0) {
            return true;
        }
    }
    return false;
}

/** A picture was taken of what is on the screen now: whether it does for the job. */
void CheckPicture() {
    const s32 number = GetCurrent();
    if (pce_GetOption("photo_jobs.on") == 0 || number < 0 || IsSet("SHOT", number) || wld::fld::g_Manager->isBattle()) {
        return;
    }
    const Job& job = JOBS[number];
    if (job.area != nullptr && pouch::g_PouchData->mapName.compare(0, strlen(job.area), job.area) != 0) {
        return;
    }
    s32 count = 0;
    for (wld::fld::npc::Npc* npc : wld::fld::g_Manager->m_NpcManager->getNpcList()) {
        count += npc != nullptr && !people::IsOurs(npc) && IsSubject(job, npc->m_Dispos.npcId) && npc->isVisible() && IsInPicture(*npc);
    }
    if (count >= job.number) {
        Set("SHOT", number);
        pages::Notify(GetText("PHOTO_JOBS_TITLE"), GetText("PHOTO_JOBS_GOT_IT"));
    }
}

void Update() {
    if (!features::IsInGame()) {
        return;
    }
    // Every way to take a picture (photo mode, the screenshot key) puts it in the same folder, so a new file there counts.
    static s32 s_Wait = 0;
    static size_t s_Known = 0;
    static bool s_IsKnown = false;
    if (pce_GetOption("photo_jobs.on") == 0 || GetCurrent() < 0) {
        s_IsKnown = false;
        return;
    }
    if (--s_Wait > 0) {
        return;
    }
    s_Wait = 10;
    size_t count = 0;
    std::error_code error;
    for (std::filesystem::directory_iterator file(std::filesystem::u8path(photo_jobs::GetFolder("photos")), error), end; !error && file != end; file.increment(error)) {
        count++;
    }
    if (s_IsKnown && count > s_Known) {
        CheckPicture();
    }
    s_Known = count;
    s_IsKnown = true;
}
features::EachFrame s_Frame(Update);

// ---------------------------------------------------------------------------------------------------------------------
// The reporter
// ---------------------------------------------------------------------------------------------------------------------

void Offer(s32 number) {
    pouch::g_Switch->setGsw(CURRENT, number + 1);
    Page page;
    page.text = [number] { return Format("PHOTO_JOBS_ASK", {GetText("PHOTO_JOBS_JOB_" + std::to_string(number)), Number(JOBS[number].pay)}); };
    page.rows = [number] {
        std::vector<Row> rows = {{GetText("PHOTO_JOBS_TAKE_JOB"), [] {
                                      pages::CloseAll();
                                      pages::OpenText(GetText("PHOTO_JOBS_HOW"));
                                  }}};
        const s32 other = GetNext(number);
        if (other >= 0 && other != number) {
            rows.push_back({GetText("PHOTO_JOBS_OTHER_JOB"), [other] {
                                pages::CloseAll();
                                Offer(other);
                            }});
        }
        return rows;
    };
    pages::Open(page);
}

void Talk() {
    const s32 number = GetCurrent();
    if (number >= 0 && IsSet("SHOT", number)) {
        Set("PAID", number);
        pouch::g_Switch->setGsw(CURRENT, 0);
        achievements::Count("photo_jobs");
        portDiscoverUsed("photo_jobs");
        const s32 paid = CountPaid();
        people::AddCoins(JOBS[number].pay + (paid == JOB_COUNT ? PAY_ALL : 0));
        // The page under it shows next.
        pages::OpenText(paid == JOB_COUNT ? GetText("PHOTO_JOBS_ALL") : Format("PHOTO_JOBS_BYLINES", {Number(paid), Number(JOB_COUNT)}));
        pages::OpenText(Format("PHOTO_JOBS_PAID", {Number(JOBS[number].pay)}));
        return;
    }
    const s32 job = number >= 0 ? number : GetNext(JOB_COUNT - 1);
    if (job < 0) {
        pages::OpenText(GetText(CountPaid() == JOB_COUNT ? "PHOTO_JOBS_AFTER" : "PHOTO_JOBS_NONE"));
        return;
    }
    Offer(job);
}

bool IsWanted() { return pce_GetOption("photo_jobs.on") != 0 && people::IsStoryAt("STG1_00"); }
// The place is that of the GameCube version of this feature, moved as the game moved its own people there; not proven.
const people::Register s_Reporter({"photo_jobs_reporter", "リポーター", "gor_01", 12.0f, 0.0f, -22.0f, 270.0f, IsWanted, Talk});

}  // namespace
}  // namespace pce
