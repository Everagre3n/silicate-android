// AutoDeco: automatic level decoration for the Geometry Dash editor.
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>

#include "AutoDecoPopup.hpp"

using namespace geode::prelude;

class $modify(AutoDecoEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        auto* spr = CircleButtonSprite::createWithSpriteFrameName("GJ_paintBtn_001.png", 0.9f, CircleBaseColor::Green, CircleBaseSize::Small);
        auto* btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(AutoDecoEditorUI::onAutoDeco));
        btn->setID("autodeco-button"_spr);

        // geode.node-ids gives the editor's menus stable IDs; the undo/redo column is on the toolbar.
        if (auto* menu = this->getChildByID("undo-menu")) {
            menu->addChild(btn);
            menu->updateLayout();
        } else {
            auto* own = CCMenu::create();
            own->setID("autodeco-menu"_spr);
            own->addChild(btn);
            auto win = CCDirector::get()->getWinSize();
            own->setPosition({win.width - 30.f, win.height - 120.f});
            this->addChild(own);
        }
        return true;
    }

    void onAutoDeco(CCObject*) {
        if (auto* p = autodeco::AutoDecoPopup::create()) p->show();
    }
};
