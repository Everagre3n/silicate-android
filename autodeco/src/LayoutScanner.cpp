#include "LayoutScanner.hpp"

#include <Geode/Geode.hpp>

using namespace geode::prelude;

namespace autodeco {

bool LayoutScanner::isGenerated(GameObject* obj) {
    if (!obj || !obj->m_groups) return false;
    int n = std::min<int>(obj->m_groupCount, (int)obj->m_groups->size());
    for (int i = 0; i < n; ++i) {
        if ((*obj->m_groups)[i] == DECO_GROUP) return true;
    }
    return false;
}

std::vector<RawObject> LayoutScanner::scan() {
    std::vector<RawObject> out;
    auto* layer = LevelEditorLayer::get();
    if (!layer) return out;
    auto* all = layer->getAllObjects();
    if (!all) return out;
    for (auto* obj : CCArrayExt<GameObject*>(all)) {
        if (!obj || isGenerated(obj)) continue;
        RawObject r;
        r.id = obj->m_objectID;
        auto p = obj->getPosition();
        r.x = p.x;
        r.y = p.y;
        r.isSolid = obj->m_objectType == GameObjectType::Solid;
        r.isHazard = obj->m_objectType == GameObjectType::Hazard;
        r.isDecoration = obj->m_objectType == GameObjectType::Decoration || obj->m_isDecoration;
        out.push_back(r);
    }
    return out;
}

}  // namespace autodeco
