#include <Geode/Geode.hpp>
#include <Geode/modify/CCLayer.hpp>
#include <Geode/modify/CCNode.hpp>
#include "IndexManager.hpp"
#include "Popups.hpp"
#include <typeinfo>
#include <string>
#include <vector>

using namespace geode::prelude;
using namespace geode_indexes;

namespace {

    std::string getDemangledOrRawTypeName(cocos2d::CCObject* obj) {
        if (!obj) return "";
        return typeid(*obj).name();
    }

    template <typename T>
    void collectNodesOfType(cocos2d::CCNode* root, std::vector<T*>& out) {
        if (!root) return;
        if (auto cast = typeinfo_cast<T*>(root)) {
            out.push_back(cast);
        }
        auto children = root->getChildren();
        if (!children) return;
        for (int i = 0; i < children->count(); ++i) {
            if (auto child = static_cast<cocos2d::CCNode*>(children->objectAtIndex(i))) {
                collectNodesOfType<T>(child, out);
            }
        }
    }

    cocos2d::CCNode* findChildByIdRecursive(cocos2d::CCNode* root, std::string const& id) {
        if (!root) return nullptr;
        if (root->getID() == id) return root;
        auto children = root->getChildren();
        if (!children) return nullptr;
        for (int i = 0; i < children->count(); ++i) {
            if (auto child = static_cast<cocos2d::CCNode*>(children->objectAtIndex(i))) {
                if (auto found = findChildByIdRecursive(child, id)) {
                    return found;
                }
            }
        }
        return nullptr;
    }

    class ButtonCallbacks : public cocos2d::CCObject {
    public:
        void onOpenIndexManager(cocos2d::CCObject*) {
            IndexManagerPopup::create()->show();
        }

        void onOpenVersionsFromModPopup(cocos2d::CCObject* sender) {
            auto node = static_cast<cocos2d::CCNode*>(sender);
            std::string modId;
            std::string modName;

            if (auto idStr = static_cast<cocos2d::CCString*>(node->getUserObject("target-mod-id"))) {
                modId = idStr->getCString();
            }
            if (auto nameStr = static_cast<cocos2d::CCString*>(node->getUserObject("target-mod-name"))) {
                modName = nameStr->getCString();
            }

            if (modId.empty()) {
                geode::Notification::create("Could not resolve mod ID for versions lookup", geode::NotificationIcon::Warning)->show();
                return;
            }
            ModVersionsPopup::create(modId, modName)->show();
        }
    };

    ButtonCallbacks* getCallbacks() {
        static auto* cb = []() {
            auto obj = new ButtonCallbacks();
            obj->retain();
            return obj;
        }();
        return cb;
    }

    void transformGeodeLoaderModItem(cocos2d::CCNode* modItemNode) {
        if (!modItemNode) return;

        bool isGeodeLoaderCard = false;
        std::vector<cocos2d::CCLabelBMFont*> labels;
        collectNodesOfType<cocos2d::CCLabelBMFont>(modItemNode, labels);

        cocos2d::CCLabelBMFont* titleLabel = nullptr;
        cocos2d::CCLabelBMFont* devLabel = nullptr;

        for (auto* lbl : labels) {
            std::string txt = lbl->getString();
            std::string lower = geode::utils::string::toLower(txt);
            if (lower == "geode" || lower.starts_with("geode v") || lbl->getID() == "title-label") {
                if (lower.find("geode") != std::string::npos && lower.find("team") == std::string::npos &&
                    lower.find("pause") == std::string::npos && lower.find("indexes") == std::string::npos) {
                    isGeodeLoaderCard = true;
                    titleLabel = lbl;
                }
            }
            if (lower == "geode team" || lbl->getID() == "developer-label") {
                if (lower == "geode team") {
                    isGeodeLoaderCard = true;
                    devLabel = lbl;
                }
            }
        }

        if (!isGeodeLoaderCard) return;

        size_t activeCount = IndexManager::get().getActiveCount();
        if (titleLabel) {
            titleLabel->setString(fmt::format("Geode Indexes ({} Active)", activeCount).c_str());
        }
        if (devLabel) {
            devLabel->setString("purpleperson354");
        }

        if (auto* verNode = findChildByIdRecursive(modItemNode, "version-label")) {
            verNode->setVisible(false);
        }

        std::vector<CCMenuItemSpriteExtra*> buttons;
        collectNodesOfType<CCMenuItemSpriteExtra>(modItemNode, buttons);
        for (auto* btn : buttons) {
            bool isViewBtn = (btn->getID() == "view-button");
            if (!isViewBtn) {
                std::vector<cocos2d::CCLabelBMFont*> btnLabels;
                collectNodesOfType<cocos2d::CCLabelBMFont>(btn, btnLabels);
                for (auto* bLbl : btnLabels) {
                    if (geode::utils::string::toLower(bLbl->getString()) == "view") {
                        isViewBtn = true;
                        break;
                    }
                }
            }

            if (isViewBtn) {
                btn->setTarget(getCallbacks(), menu_selector(ButtonCallbacks::onOpenIndexManager));
            }
        }
    }
    void setupModsLayerQuickAccess(cocos2d::CCNode* modsLayerNode) {
        if (!modsLayerNode) return;
        auto* actionsMenu = typeinfo_cast<cocos2d::CCMenu*>(findChildByIdRecursive(modsLayerNode, "actions-menu"));
        if (!actionsMenu) return;
        if (actionsMenu->getChildByID("geode-indexes-quick-btn"_spr)) return;

        auto spr = CircleButtonSprite::createWithSpriteFrameName(
            "GJ_searchBtn_001.png",
            1.f,
            CircleBaseColor::Green,
            CircleBaseSize::Small
        );
        spr->setScale(0.75f);

        auto btn = CCMenuItemSpriteExtra::create(
            spr,
            getCallbacks(),
            menu_selector(ButtonCallbacks::onOpenIndexManager)
        );
        btn->setID("geode-indexes-quick-btn"_spr);
        actionsMenu->addChild(btn);
        actionsMenu->updateLayout();
    }

    std::string resolveModIdFromPopup(cocos2d::CCNode* popupNode) {
        std::vector<cocos2d::CCLabelBMFont*> labels;
        collectNodesOfType<cocos2d::CCLabelBMFont>(popupNode, labels);

        std::string candidateTitle;
        for (auto* lbl : labels) {
            std::string txt = geode::utils::string::trim(lbl->getString());
            if (txt.empty()) continue;

            if (txt.find('.') != std::string::npos && txt.find(' ') == std::string::npos && txt.size() > 4) {
                for (auto* installed : Loader::get()->getAllMods()) {
                    if (installed->getID() == txt) return txt;
                }
                for (auto const& merged : IndexManager::get().getAllMergedMods()) {
                    if (merged.id == txt) return txt;
                }
            }

            if (lbl->getID() == "title-label" || candidateTitle.empty()) {
                candidateTitle = txt;
            }
        }

        if (!candidateTitle.empty()) {
            std::string lowerTitle = geode::utils::string::toLower(candidateTitle);
            for (auto* installed : Loader::get()->getAllMods()) {
                if (geode::utils::string::toLower(installed->getName()) == lowerTitle) {
                    return installed->getID();
                }
            }
            for (auto const& merged : IndexManager::get().getAllMergedMods()) {
                if (geode::utils::string::toLower(merged.name) == lowerTitle) {
                    return merged.id;
                }
            }
        }

        return "";
    }

    void setupModPopupVersionsButton(cocos2d::CCNode* modPopupNode) {
        if (!modPopupNode) return;
        if (findChildByIdRecursive(modPopupNode, "versions-button"_spr)) return;

        std::string resolvedId = resolveModIdFromPopup(modPopupNode);
        std::string resolvedName = resolvedId;
        if (auto* titleLbl = typeinfo_cast<cocos2d::CCLabelBMFont*>(findChildByIdRecursive(modPopupNode, "title-label"))) {
            resolvedName = titleLbl->getString();
        }

        std::vector<cocos2d::CCMenu*> menus;
        collectNodesOfType<cocos2d::CCMenu>(modPopupNode, menus);

        cocos2d::CCMenu* targetMenu = nullptr;
        for (auto* menu : menus) {
            std::string id = menu->getID();
            if (id == "install-menu" || id == "right-menu" || id == "buttons-menu" || id == "actions-menu") {
                targetMenu = menu;
                break;
            }
        }

        auto verSpr = geode::ButtonSprite::create("Versions", "goldFont.fnt", "GJ_button_01.png", 0.65f);
        auto verBtn = CCMenuItemSpriteExtra::create(
            verSpr,
            getCallbacks(),
            menu_selector(ButtonCallbacks::onOpenVersionsFromModPopup)
        );
        verBtn->setID("versions-button"_spr);
        verBtn->setUserObject("target-mod-id", cocos2d::CCString::create(resolvedId));
        verBtn->setUserObject("target-mod-name", cocos2d::CCString::create(resolvedName));

        if (targetMenu) {
            targetMenu->addChild(verBtn);
            targetMenu->updateLayout();
        } else {
            auto fallbackMenu = cocos2d::CCMenu::create();
            fallbackMenu->setID("versions-menu"_spr);
            auto size = modPopupNode->getContentSize();
            fallbackMenu->setPosition({size.width / 2.f, 28.f});
            fallbackMenu->addChild(verBtn);
            modPopupNode->addChild(fallbackMenu, 20);
        }
    }

} // namespace

$on_mod(Loaded) {
    IndexManager::get().loadConfig();
    if (Mod::get()->getSettingValue<bool>("auto-merge-on-startup")) {
        IndexManager::get().syncAllIndexes();
    }
}

class $modify(IndexesNodeHook, cocos2d::CCNode) {
    bool init() {
        if (!CCNode::init()) return false;

        std::string typeName = getDemangledOrRawTypeName(this);
        if (typeName.find("ModItem") != std::string::npos) {
            geode::queueInMainThread([self = Ref(this)]() {
                transformGeodeLoaderModItem(self);
            });
        }
        return true;
    }
};

class $modify(IndexesLayerHook, cocos2d::CCLayer) {
    bool init() {
        if (!CCLayer::init()) return false;

        std::string typeName = getDemangledOrRawTypeName(this);
        if (typeName.find("ModsLayer") != std::string::npos) {
            geode::queueInMainThread([self = Ref(this)]() {
                setupModsLayerQuickAccess(self);
            });
        } else if (typeName.find("ModPopup") != std::string::npos) {
            geode::queueInMainThread([self = Ref(this)]() {
                setupModPopupVersionsButton(self);
            });
        }
        return true;
    }
};
