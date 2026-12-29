// Goes on with the rows of the audience left and right of the stands, for a picture wider than 16:9: each added fan is a second
// model of one in the stands, a whole row's width beside it, that does what that one does. The battle knows nothing of them.
//
// Not proven on a screen: that the hall goes on to the sides far enough, and that nothing else of it stands there.
#include <math.h>

#include <algorithm>

#include "encore/audience_events.h"
#include "encore/features.h"
#include "gfx/handle.h"
#include "gfx/models/default_obj.h"
#include "gfx/scene_obj.h"
#include "paper_cut/comfort_setting.h"
#include "pouch/pouch.h"
#include "wide_picture/wide_picture.h"
#include "wld/base/model.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/ui/ui.h"
#include "wld/res/res.h"
#include "wld/res/res_model.h"

using namespace wld::btl;
using wld::base::Model;

namespace {

const pce::paper_cut::Setting s_IsOn("wide_audience");

const f32 SEAT_WIDTH = 25.0f;
const f32 ROW_WIDTH = SEAT_WIDTH * AUDIENCE_COLUMNS;
const s32 NEW_PER_FRAME = 4;  // models take time to make

struct Fan {
    gfx::Handle<Model> model;
    s32 anime = -1;
    const char* kind = nullptr;  // the file of the one it is made after
};
// Every member has at most one: those of the left half sit beyond the right end of the row, the others beyond the left end.
Fan s_Fans[AUDIENCE_MAX];

void Remove(s32 no) {
    Fan& fan = s_Fans[no];
    if (Model* model = fan.model.get()) {
        model->destroy();
    }
    fan = Fan();
}

/** How many seats a row gets on each side. */
s32 GetSeats() {
    const f32 width = s_IsOn.IsOn() ? wide_picture::GetWidth() : 1.0f;
    if (width < 1.02f) {
        return 0;
    }
    // One more for the edge. Half a row is as far as single copies reach.
    return std::min(static_cast<s32>(ceilf(ROW_WIDTH * 0.5f * (width - 1.0f) / SEAT_WIDTH)) + 1, AUDIENCE_COLUMNS / 2);
}

/** Whether a fan sits and watches; one that comes, goes or acts on its own is not doubled. */
bool IsWatching(const AudienceMember& member) {
    return (member.m_Flags & AUDIENCE_FLAG_FREE_MASK) == audience::BATTLE_AUDIENCE_FLAG_ENABLE &&
           (member.m_Flags & audience::BATTLE_AUDIENCE_FLAG_DRAW) != 0 && member.m_Kind != audience::AUDIENCE_KIND_LUIGI &&
           (member.m_Status < audience::AUDIENCE_STATUS_ENTER || member.m_Status == audience::AUDIENCE_STATUS_SLEEP ||
            member.m_Status == audience::AUDIENCE_STATUS_SHELL);
}

/** As AudienceWork makes its members' models. */
void Make(Fan* fan, const AudienceMember& member) {
    wld::res::ResModel* file = member.m_ModelRes.getAs<wld::res::ResModel>();
    if (file == nullptr || !file->isLoaded() || member.m_Scene == nullptr) {
        return;
    }
    Model* model = new Model(member.m_Scene);
    member.m_Scene->addUpdateObj(model);
    fan->model = gfx::Handle<Model>(model);
    fan->kind = member.m_ModelName;
    model->addObj("aud_wide", file, 1);
    model->disableSoundSignal(true, true);
    model->m_CurrentObj = 0;
    model->getObj()->enablePeraShadow(true);
    model->m_Visible = false;
}

}  // namespace

void pce_AudienceMemberLeaves(s32 no) {
    if (no < AUDIENCE_MAX) {
        Remove(no);
    }
}

void pce_AudiencePlaced() {
    const s32 seats = GetSeats();
    s32 made = 0;
    for (s32 no = 0; no < AUDIENCE_MAX; no++) {
        AudienceMember& member = g_BattleWork->m_Audience->m_Members[no];
        Fan& fan = s_Fans[no];
        Model* original = member.m_Model.get();
        const s32 column = no % AUDIENCE_COLUMNS;
        const bool goesRight = column < AUDIENCE_COLUMNS / 2;
        const bool isWanted = (goesRight ? column : AUDIENCE_COLUMNS - 1 - column) < seats;
        if (!isWanted || original == nullptr || (fan.kind != nullptr && fan.kind != member.m_ModelName)) {
            Remove(no);
            continue;
        }
        if (fan.model.get() == nullptr) {
            if (made >= NEW_PER_FRAME || !IsWatching(member)) {
                continue;
            }
            made++;
            fan = Fan();
            Make(&fan, member);
        }
        Model* model = fan.model.get();
        if (model == nullptr) {
            continue;
        }
        model->m_Visible = IsWatching(member);
        if (!model->m_Visible) {
            continue;
        }
        if (member.m_Anime >= 0 && fan.anime != member.m_Anime && member.m_Anims != nullptr &&
            member.m_Anims[member.m_Anime] != nullptr) {
            fan.anime = member.m_Anime;
            model->changeAnime(member.m_Anims[member.m_Anime], 0, 0);
        }
        math::Mtx43 matrix;
        matrix._m = original->getSrt().m_WorldMatrix._m;
        math::Vec3 place = matrix.get_axis_w();
        place.set_x(place.get_x() + (goesRight ? ROW_WIDTH : -ROW_WIDTH) * wld::btl::ui::g_DispScale);
        matrix.set_axis_w(place);
        model->getSrt().setWorldMatrix(matrix);
    }
}
