#include "wardrobe_costumes/figure.h"

#include <algorithm>
#include <mutex>

#include "encore/costumes.h"
#include "gfx/model_translucent_renderer.h"
#include "gfx/models/default_obj.h"
#include "gfx/models/pera_chara.h"
#include "gfx/scene_obj.h"
#include "gfx/shape.h"
#include "wld/base/model.h"
#include "wld/chr/chr.h"
#include "wld/fld/data.h"
#include "wld/res/manager.h"

namespace pce {
namespace wardrobe {
namespace {

// A battle's models can be deleted on another thread.
std::mutex s_Mutex;
std::vector<Figure*>& GetFigures() {
    static std::vector<Figure*> s_Figures;
    return s_Figures;
}

}  // namespace

gfx::models::DefaultObj* GetObj(const wld::base::Model* model, size_t index) {
    return index < model->m_Objs.size() && model->m_Objs[index] != nullptr ? model->m_Objs[index]->obj : nullptr;
}

Figure::Figure(const wld::base::Model* host, const std::vector<std::string>& files, bool isBattle)
    : m_Host(host), m_Loads(new wld::chr::ModelCtrl(host->m_Scene)) {
    ask(files, isBattle);
}

Figure::Figure(gfx::SceneObj* scene, const std::vector<std::string>& files) : m_Host(nullptr), m_Loads(new wld::chr::ModelCtrl(scene)) {
    ask(files, false);
}

Figure::Figure(gfx::SceneObj* scene, const wld::fld::data::ModelSet* set) : m_Host(nullptr), m_Loads(new wld::chr::ModelCtrl(scene)) {
    wld::res::PushCategory(wld::res::RES_CATEGORY_MAP);
    m_Loads->setup(set, false, nullptr, true, nullptr);
    wld::res::g_ResManager->popCategory();
    std::lock_guard<std::mutex> lock(s_Mutex);
    GetFigures().push_back(this);
}

void Figure::ask(const std::vector<std::string>& files, bool isBattle) {
    wld::res::PushCategory(isBattle ? wld::res::RES_CATEGORY_BATTLE : wld::res::RES_CATEGORY_MAP);
    for (const std::string& file : files) {
        m_Loads->request("character/pera", file.c_str(), false, true, nullptr, nullptr);
    }
    wld::res::g_ResManager->popCategory();
    std::lock_guard<std::mutex> lock(s_Mutex);
    GetFigures().push_back(this);
}

Figure::~Figure() {
    std::lock_guard<std::mutex> lock(s_Mutex);
    std::vector<Figure*>& figures = GetFigures();
    figures.erase(std::remove(figures.begin(), figures.end(), this), figures.end());
}

wld::base::Model* Figure::getModel() const { return m_Loads != nullptr ? m_Loads->m_Model.get() : nullptr; }

bool Figure::build() {
    if (m_Loads == nullptr || getModel() != nullptr || !m_Loads->m_Set->isDone()) {
        return false;
    }
    auto* model = new wld::base::Model(m_Loads->m_Scene);
    m_Loads->m_Scene->addUpdateObj(model);
    static_cast<::util::HandleBase&>(m_Loads->m_Model) =
        ::util::Handle<wld::base::Model>(model, ::util::Handle<wld::base::Model>::SetTag());
    model->disableSoundSignal(true, true);
    model->m_Visible = false;
    const wld::fld::data::ModelSet* const set = m_Loads->m_MotionSource;
    const bool isPaper = set == nullptr || set->m_Files->m_Kind == 0;
    m_Loads->m_ModelKind = isPaper ? static_cast<int>(wld::chr::ModelCtrl::KIND_PAPER) : 0;
    m_Loads->m_Set->build(model, "pce_figure", m_Loads->m_ModelKind);
    const gfx::ModelTranslucentComponent* first = nullptr;
    for (size_t i = 0; i < model->m_Objs.size(); i++) {
        gfx::models::DefaultObj* obj = GetObj(model, i);
        if (obj == nullptr) {
            continue;
        }
        // As the game sets up its paper characters.
        for (const auto& shape : obj->m_Shapes) {
            shape->m_UsesSceneShader = false;
        }
        auto* translucent = obj->addComponent<gfx::ModelTranslucentComponent>();
        translucent->attach(obj, first, gfx::ModelTranslucentCtrl::InitArg());
        first = first != nullptr ? first : translucent;
        if (obj->isPeraChara()) {
            static_cast<gfx::models::PeraChara*>(obj)->postAddComponent();
            obj->enablePeraShadow(true);
        }
    }
    return true;
}

void Figure::setPlace(const math::Mtx43& place) {
    if (wld::base::Model* model = getModel()) {
        model->getSrt().setWorldMatrix(place);
        model->getSrt().m_KeepMatrix = true;
    }
}

void Figure::show(bool isShown) {
    if (wld::base::Model* model = getModel()) {
        model->m_Visible = isShown;
    }
}

void Figure::ForgetHost(const wld::base::Model* host) {
    std::vector<std::unique_ptr<wld::chr::ModelCtrl>> gone;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        for (Figure* figure : GetFigures()) {
            if (figure->m_Host == host) {
                gone.push_back(std::move(figure->m_Loads));
                figure->m_Host = nullptr;
            }
        }
    }
    // Deleted here, outside the lock: the figures' own models come through this function as well.
}

}  // namespace wardrobe
}  // namespace pce

void pce_ForgetWearer(const wld::base::Model* model) { pce::wardrobe::Figure::ForgetHost(model); }
