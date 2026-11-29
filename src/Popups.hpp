#pragma once

#include "IndexManager.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <cmath>
#include <string>

namespace geode_indexes {

    enum class GdCompatibility {
        Compatible,
        OlderThanCurrent,
        NewerThanCurrent
    };

    inline double parseGdVersionNumeric(std::string const& ver) {
        std::string clean;
        for (char c : ver) {
            if ((c >= '0' && c <= '9') || c == '.') {
                clean.push_back(c);
            }
        }
        if (clean.empty()) return -1.0;
        try {
            return std::stod(clean);
        } catch (...) {
            return -1.0;
        }
    }

    inline GdCompatibility checkGdCompatibility(std::string const& targetGd) {
        if (targetGd.empty() || targetGd == "*") {
            return GdCompatibility::Compatible;
        }
        std::string currentGd = geode::Loader::get()->getGameVersion();
        if (targetGd == currentGd) {
            return GdCompatibility::Compatible;
        }

        double targetNum = parseGdVersionNumeric(targetGd);
        double currentNum = parseGdVersionNumeric(currentGd);
        if (targetNum > 0.0 && currentNum > 0.0) {
            if (std::abs(targetNum - currentNum) < 0.00001) {
                return GdCompatibility::Compatible;
            }
            return (targetNum < currentNum)
                ? GdCompatibility::OlderThanCurrent
                : GdCompatibility::NewerThanCurrent;
        }
        return GdCompatibility::NewerThanCurrent;
    }

    inline void performGeodeDownloadAndInstall(ModVersionEntry const& entry) {
        geode::Notification::create(
            fmt::format("Downloading {} {}...", entry.modName, entry.version),
            geode::NotificationIcon::Loading,
            2.5f
        )->show();

        auto req = geode::utils::web::WebRequest();
        req.userAgent("GeodeIndexes/1.0.0");

        static geode::async::TaskHolder<geode::utils::web::WebResponse> s_downloadHolder;
        s_downloadHolder.spawn(
            req.get(entry.downloadUrl),
            [entry](geode::utils::web::WebResponse res) {
                if (!res.ok()) {
                    geode::FLAlertLayer::create(
                        "Download Failed",
                        fmt::format(
                            "Could not download <cy>{}</c> (<cg>{}</c>).\nHTTP Status: <cr>{}</c>",
                            entry.modName, entry.version, res.code()
                        ),
                        "OK"
                    )->show();
                    return;
                }

                auto bytes = res.data();
                if (bytes.empty()) {
                    geode::FLAlertLayer::create(
                        "Download Failed",
                        "Received an empty .geode package from the server.",
                        "OK"
                    )->show();
                    return;
                }

                auto modsDir = geode::Mod::get()->getPackagePath().parent_path();
                std::string safeId = entry.modId;
                for (char& c : safeId) {
                    if (c == '/' || c == '\\' || c == ':') c = '_';
                }
                auto outPath = modsDir / fmt::format("{}.geode", safeId);

                auto writeRes = geode::utils::file::writeBinary(outPath, bytes);
                if (writeRes.isErr()) {
                    geode::FLAlertLayer::create(
                        "Install Error",
                        fmt::format("Failed to save .geode file:\n{}", writeRes.unwrapErr()),
                        "OK"
                    )->show();
                    return;
                }

                geode::createQuickPopup(
                    "Mod Installed",
                    fmt::format(
                        "<cg>{}</c> (<cy>{}</c>) was downloaded to your Geode mods folder.\n"
                        "Restart Geometry Dash now to load it?",
                        entry.modName, entry.version
                    ),
                    "Later",
                    "Restart",
                    [](auto*, bool restart) {
                        if (restart) {
                            geode::utils::game::restart();
                        }
                    }
                );
            }
        );
    }

    inline void triggerInstallWithVersionCheck(ModVersionEntry const& entry) {
        std::string currentGd = geode::Loader::get()->getGameVersion();
        auto compat = checkGdCompatibility(entry.gdVersion);

        if (compat != GdCompatibility::Compatible) {
            std::string relation = (compat == GdCompatibility::OlderThanCurrent)
                ? "an <co>older</c>"
                : "a <cr>newer</c>";

            geode::createQuickPopup(
                "Experimental Version Warning",
                fmt::format(
                    "<cy>{}</c> (<cg>{}</c>) is built for {} Geometry Dash version (<cr>{}</c>), "
                    "which does not match your current GD version (<cg>{}</c>).\n\n"
                    "Installing versions from before or after your current GD update may cause crashes or missing bindings. "
                    "Download and install anyway?",
                    entry.modName,
                    entry.version,
                    relation,
                    entry.gdVersion,
                    currentGd
                ),
                "Cancel",
                "Install Anyway",
                [entry](auto*, bool confirmed) {
                    if (confirmed) {
                        performGeodeDownloadAndInstall(entry);
                    }
                }
            );
        } else {
            performGeodeDownloadAndInstall(entry);
        }
}
    class AddIndexPopup : public geode::Popup {
    protected:
        geode::TextInput* m_nameInput = nullptr;
        geode::TextInput* m_urlInput = nullptr;
        IndexType m_selectedType = IndexType::GeodeAPI;
        CCMenuItemSpriteExtra* m_apiTypeBtn = nullptr;
        CCMenuItemSpriteExtra* m_ghTypeBtn = nullptr;
        geode::Function<void()> m_onAdded;

        bool init(geode::Function<void()> onAdded) {
            if (!Popup::init(360.f, 230.f)) return false;

            m_onAdded = std::move(onAdded);
            this->setTitle("Add Mod Index");

            auto winSize = m_mainLayer->getContentSize();

            m_nameInput = geode::TextInput::create(300.f, "Display Name (e.g. Underground List)");
            m_nameInput->setPosition({winSize.width / 2.f, winSize.height - 65.f});
            m_nameInput->setCommonFilter(geode::CommonFilter::Any);
            m_mainLayer->addChild(m_nameInput);

            m_urlInput = geode::TextInput::create(300.f, "Index API URL or GitHub Repo URL");
            m_urlInput->setPosition({winSize.width / 2.f, winSize.height - 108.f});
            m_urlInput->setCommonFilter(geode::CommonFilter::Any);
            m_mainLayer->addChild(m_urlInput);

            auto typeMenu = cocos2d::CCMenu::create();
            typeMenu->setPosition({winSize.width / 2.f, winSize.height - 150.f});
            m_mainLayer->addChild(typeMenu);

            auto apiSpr = geode::ButtonSprite::create("Geode API", "goldFont.fnt", "GJ_button_01.png", 0.7f);
            m_apiTypeBtn = CCMenuItemSpriteExtra::create(apiSpr, this, menu_selector(AddIndexPopup::onSelectApi));
            m_apiTypeBtn->setPosition({-75.f, 0.f});
            typeMenu->addChild(m_apiTypeBtn);

            auto ghSpr = geode::ButtonSprite::create("GitHub .txt Repo", "goldFont.fnt", "GJ_button_04.png", 0.7f);
            m_ghTypeBtn = CCMenuItemSpriteExtra::create(ghSpr, this, menu_selector(AddIndexPopup::onSelectGitHub));
            m_ghTypeBtn->setPosition({75.f, 0.f});
            typeMenu->addChild(m_ghTypeBtn);

            auto addSpr = geode::ButtonSprite::create("Add Index", "goldFont.fnt", "GJ_button_01.png", 0.85f);
            auto addBtn = CCMenuItemSpriteExtra::create(addSpr, this, menu_selector(AddIndexPopup::onConfirmAdd));
            addBtn->setPosition({0.f, -42.f});
            typeMenu->addChild(addBtn);

            return true;
        }

        void updateTypeButtons() {
            m_apiTypeBtn->setNormalImage(geode::ButtonSprite::create(
                "Geode API", "goldFont.fnt",
                m_selectedType == IndexType::GeodeAPI ? "GJ_button_01.png" : "GJ_button_04.png",
                0.7f
            ));
            m_ghTypeBtn->setNormalImage(geode::ButtonSprite::create(
                "GitHub .txt Repo", "goldFont.fnt",
                m_selectedType == IndexType::GitHubRepoList ? "GJ_button_01.png" : "GJ_button_04.png",
                0.7f
            ));
        }

        void onSelectApi(cocos2d::CCObject*) {
            m_selectedType = IndexType::GeodeAPI;
            updateTypeButtons();
        }

        void onSelectGitHub(cocos2d::CCObject*) {
            m_selectedType = IndexType::GitHubRepoList;
            updateTypeButtons();
        }

        void onConfirmAdd(cocos2d::CCObject*) {
            std::string url = geode::utils::string::trim(m_urlInput->getString());
            std::string name = geode::utils::string::trim(m_nameInput->getString());

            if (url.empty()) {
                geode::Notification::create("Please enter an Index or GitHub URL", geode::NotificationIcon::Error)->show();
                return;
            }

            if (!url.starts_with("http://") && !url.starts_with("https://")) {
                url = "https://" + url;
            }

            IndexManager::get().addSource(name, url, m_selectedType);
            if (m_onAdded) m_onAdded();
            this->onClose(nullptr);
        }

    public:
        static AddIndexPopup* create(geode::Function<void()> onAdded) {
            auto ret = new AddIndexPopup();
            if (ret->init(std::move(onAdded))) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };
    class ModVersionsPopup : public geode::Popup {
    protected:
        std::string m_modId;
        std::string m_modTitle;
        geode::ScrollLayer* m_scrollLayer = nullptr;
        cocos2d::CCLabelBMFont* m_statusLabel = nullptr;
        std::vector<ModVersionEntry> m_versions;

        bool init(std::string modId, std::string modTitle) {
            if (!Popup::init(380.f, 250.f)) return false;

            m_modId = std::move(modId);
            m_modTitle = m_modId;
            if (!modTitle.empty()) m_modTitle = std::move(modTitle);

            this->setTitle(fmt::format("Versions: {}", m_modTitle));

            auto winSize = m_mainLayer->getContentSize();

            auto bg = cocos2d::extension::CCScale9Sprite::create("square02b_001.png");
            bg->setColor({0, 0, 0});
            bg->setOpacity(90);
            bg->setContentSize({340.f, 180.f});
            bg->setPosition({winSize.width / 2.f, winSize.height / 2.f - 10.f});
            m_mainLayer->addChild(bg);

            m_scrollLayer = geode::ScrollLayer::create({336.f, 176.f});
            m_scrollLayer->setPosition({winSize.width / 2.f - 168.f, winSize.height / 2.f - 98.f});
            m_mainLayer->addChild(m_scrollLayer);

            m_statusLabel = cocos2d::CCLabelBMFont::create("Fetching all versions across active indexes...", "bigFont.fnt");
            m_statusLabel->setScale(0.38f);
            m_statusLabel->setPosition({winSize.width / 2.f, winSize.height / 2.f - 10.f});
            m_mainLayer->addChild(m_statusLabel);

            IndexManager::get().fetchModVersionsLive(m_modId, [this](std::vector<ModVersionEntry> versions) {
                if (!this->getParent()) return;
                m_versions = std::move(versions);
                populateList();
            });

            return true;
        }

        void populateList() {
            m_scrollLayer->m_contentLayer->removeAllChildren();

            if (m_versions.empty()) {
                m_statusLabel->setString("No versions found in active indexes.");
                m_statusLabel->setVisible(true);
                return;
            }
            m_statusLabel->setVisible(false);

            float rowHeight = 40.f;
            float totalHeight = std::max(176.f, rowHeight * static_cast<float>(m_versions.size()));
            m_scrollLayer->m_contentLayer->setContentSize({336.f, totalHeight});

            for (size_t i = 0; i < m_versions.size(); ++i) {
                auto const& ver = m_versions[i];
                float yPos = totalHeight - (static_cast<float>(i) + 0.5f) * rowHeight;

                auto row = cocos2d::CCNode::create();
                row->setContentSize({336.f, rowHeight});
                row->setPosition({0.f, yPos - rowHeight / 2.f});

                auto rowBg = cocos2d::extension::CCScale9Sprite::create("square02b_001.png");
                rowBg->setColor(i % 2 == 0 ? cocos2d::ccColor3B{35, 35, 50} : cocos2d::ccColor3B{25, 25, 38});
                rowBg->setOpacity(180);
                rowBg->setContentSize({332.f, 36.f});
                rowBg->setPosition({168.f, rowHeight / 2.f});
                row->addChild(rowBg);

                auto compat = checkGdCompatibility(ver.gdVersion);
                bool mismatch = (compat != GdCompatibility::Compatible);

                std::string verText = fmt::format("{}  (GD {})", ver.version, ver.gdVersion);
                auto verLabel = cocos2d::CCLabelBMFont::create(verText.c_str(), "bigFont.fnt");
                verLabel->setScale(0.38f);
                verLabel->setAnchorPoint({0.f, 0.5f});
                verLabel->setPosition({10.f, 25.f});
                if (compat == GdCompatibility::OlderThanCurrent) {
                    verLabel->setColor({255, 210, 90});
                } else if (compat == GdCompatibility::NewerThanCurrent) {
                    verLabel->setColor({255, 130, 110});
                } else {
                    verLabel->setColor({120, 255, 140});
                }
                row->addChild(verLabel);

                const char* tagText = "[Compatible]";
                if (compat == GdCompatibility::OlderThanCurrent) tagText = "[Older GD Warning]";
                else if (compat == GdCompatibility::NewerThanCurrent) tagText = "[Newer GD Warning]";

                std::string subText = fmt::format("Source: {} {}", ver.sourceName, tagText);
                auto srcLabel = cocos2d::CCLabelBMFont::create(subText.c_str(), "chatFont.fnt");
                srcLabel->setScale(0.55f);
                srcLabel->setAnchorPoint({0.f, 0.5f});
                srcLabel->setPosition({10.f, 11.f});
                srcLabel->setColor({210, 210, 210});
                row->addChild(srcLabel);

                auto menu = cocos2d::CCMenu::create();
                menu->setPosition({0.f, 0.f});
                row->addChild(menu);

                auto instSpr = geode::ButtonSprite::create(
                    "Install", "goldFont.fnt",
                    mismatch ? "GJ_button_06.png" : "GJ_button_01.png",
                    0.55f
                );
                auto instBtn = CCMenuItemSpriteExtra::create(instSpr, this, menu_selector(ModVersionsPopup::onInstallVersion));
                instBtn->setTag(static_cast<int>(i));
                instBtn->setPosition({292.f, rowHeight / 2.f});
                menu->addChild(instBtn);

                m_scrollLayer->m_contentLayer->addChild(row);
            }

            m_scrollLayer->scrollToTop();
        }

        void onInstallVersion(cocos2d::CCObject* sender) {
            int idx = sender->getTag();
            if (idx < 0 || idx >= static_cast<int>(m_versions.size())) return;
            triggerInstallWithVersionCheck(m_versions[idx]);
        }

    public:
        static ModVersionsPopup* create(std::string modId, std::string modTitle = "") {
            auto ret = new ModVersionsPopup();
            if (ret->init(std::move(modId), std::move(modTitle))) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };
    class MergedCatalogPopup : public geode::Popup {
    protected:
        geode::TextInput* m_searchInput = nullptr;
        geode::ScrollLayer* m_scrollLayer = nullptr;
        cocos2d::CCLabelBMFont* m_emptyLabel = nullptr;

        bool init() {
            if (!Popup::init(420.f, 270.f)) return false;

            this->setTitle("Merged Multi-Index Catalog");
            auto winSize = m_mainLayer->getContentSize();

            m_searchInput = geode::TextInput::create(300.f, "Search mods across all active indexes...");
            m_searchInput->setPosition({winSize.width / 2.f - 40.f, winSize.height - 52.f});
            m_searchInput->setCallback([this](std::string const&) {
                this->refreshCatalogList();
            });
            m_mainLayer->addChild(m_searchInput);

            auto menu = cocos2d::CCMenu::create();
            menu->setPosition({0.f, 0.f});
            m_mainLayer->addChild(menu);

            auto syncSpr = geode::ButtonSprite::create("Sync", "goldFont.fnt", "GJ_button_01.png", 0.65f);
            auto syncBtn = CCMenuItemSpriteExtra::create(syncSpr, this, menu_selector(MergedCatalogPopup::onSyncClicked));
            syncBtn->setPosition({winSize.width - 52.f, winSize.height - 52.f});
            menu->addChild(syncBtn);

            auto bg = cocos2d::extension::CCScale9Sprite::create("square02b_001.png");
            bg->setColor({0, 0, 0});
            bg->setOpacity(95);
            bg->setContentSize({384.f, 182.f});
            bg->setPosition({winSize.width / 2.f, winSize.height / 2.f - 20.f});
            m_mainLayer->addChild(bg);

            m_scrollLayer = geode::ScrollLayer::create({380.f, 178.f});
            m_scrollLayer->setPosition({winSize.width / 2.f - 190.f, winSize.height / 2.f - 109.f});
            m_mainLayer->addChild(m_scrollLayer);

            m_emptyLabel = cocos2d::CCLabelBMFont::create("Loading merged catalog...", "bigFont.fnt");
            m_emptyLabel->setScale(0.38f);
            m_emptyLabel->setPosition({winSize.width / 2.f, winSize.height / 2.f - 20.f});
            m_mainLayer->addChild(m_emptyLabel);

            if (IndexManager::get().getAllMergedMods().empty()) {
                onSyncClicked(nullptr);
            } else {
                refreshCatalogList();
            }

            return true;
        }

        void onSyncClicked(cocos2d::CCObject*) {
            m_emptyLabel->setString("Syncing active indexes & GitHub repos...");
            m_emptyLabel->setVisible(true);
            IndexManager::get().syncAllIndexes([this]() {
                if (!this->getParent()) return;
                this->refreshCatalogList();
            });
        }

        void refreshCatalogList() {
            m_scrollLayer->m_contentLayer->removeAllChildren();
            auto allMods = IndexManager::get().getAllMergedMods();
            std::string query = geode::utils::string::toLower(geode::utils::string::trim(m_searchInput->getString()));

            std::vector<MergedModEntry> filtered;
            for (auto const& m : allMods) {
                if (query.empty() ||
                    geode::utils::string::toLower(m.name).find(query) != std::string::npos ||
                    geode::utils::string::toLower(m.id).find(query) != std::string::npos ||
                    geode::utils::string::toLower(m.developer).find(query) != std::string::npos) {
                    filtered.push_back(m);
                }
            }

            if (filtered.empty()) {
                m_emptyLabel->setString("No mods found. Add or sync an index!");
                m_emptyLabel->setVisible(true);
                return;
            }
            m_emptyLabel->setVisible(false);

            float rowHeight = 42.f;
            float totalHeight = std::max(178.f, rowHeight * static_cast<float>(filtered.size()));
            m_scrollLayer->m_contentLayer->setContentSize({380.f, totalHeight});

            for (size_t i = 0; i < filtered.size(); ++i) {
                auto const& mod = filtered[i];
                float yPos = totalHeight - (static_cast<float>(i) + 0.5f) * rowHeight;

                auto row = cocos2d::CCNode::create();
                row->setContentSize({380.f, rowHeight});
                row->setPosition({0.f, yPos - rowHeight / 2.f});

                auto rowBg = cocos2d::extension::CCScale9Sprite::create("square02b_001.png");
                rowBg->setColor(i % 2 == 0 ? cocos2d::ccColor3B{35, 42, 55} : cocos2d::ccColor3B{26, 31, 42});
                rowBg->setOpacity(190);
                rowBg->setContentSize({376.f, 38.f});
                rowBg->setPosition({190.f, rowHeight / 2.f});
                row->addChild(rowBg);

                auto titleLbl = cocos2d::CCLabelBMFont::create(mod.name.c_str(), "bigFont.fnt");
                titleLbl->setScale(0.4f);
                titleLbl->setAnchorPoint({0.f, 0.5f});
                titleLbl->setPosition({10.f, 27.f});
                row->addChild(titleLbl);

                std::string latestVer = mod.versions.empty() ? "?" : mod.versions.front().version;
                std::string meta = fmt::format("by {}  |  Latest: {} ({} versions)", mod.developer, latestVer, mod.versions.size());
                auto subLbl = cocos2d::CCLabelBMFont::create(meta.c_str(), "chatFont.fnt");
                subLbl->setScale(0.55f);
                subLbl->setAnchorPoint({0.f, 0.5f});
                subLbl->setPosition({10.f, 12.f});
                subLbl->setColor({200, 220, 255});
                row->addChild(subLbl);

                auto menu = cocos2d::CCMenu::create();
                menu->setPosition({0.f, 0.f});
                row->addChild(menu);

                auto verSpr = geode::ButtonSprite::create("Versions", "goldFont.fnt", "GJ_button_01.png", 0.55f);
                auto verBtn = CCMenuItemSpriteExtra::create(verSpr, this, menu_selector(MergedCatalogPopup::onOpenVersions));
                verBtn->setUserObject("mod-id", cocos2d::CCString::create(mod.id));
                verBtn->setUserObject("mod-name", cocos2d::CCString::create(mod.name));
                verBtn->setPosition({332.f, rowHeight / 2.f});
                menu->addChild(verBtn);

                m_scrollLayer->m_contentLayer->addChild(row);
            }

            m_scrollLayer->scrollToTop();
        }

        void onOpenVersions(cocos2d::CCObject* sender) {
            auto node = static_cast<cocos2d::CCNode*>(sender);
            auto idStr = static_cast<cocos2d::CCString*>(node->getUserObject("mod-id"));
            auto nameStr = static_cast<cocos2d::CCString*>(node->getUserObject("mod-name"));
            if (idStr) {
                ModVersionsPopup::create(idStr->getCString(), nameStr ? nameStr->getCString() : "")->show();
            }
        }

    public:
        static MergedCatalogPopup* create() {
            auto ret = new MergedCatalogPopup();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };
    class IndexManagerPopup : public geode::Popup {
    protected:
        geode::ScrollLayer* m_scrollLayer = nullptr;
        cocos2d::CCLabelBMFont* m_headerInfo = nullptr;

        bool init() {
            if (!Popup::init(420.f, 275.f)) return false;

            this->setTitle("Geode Indexes Manager");
            auto winSize = m_mainLayer->getContentSize();

            m_headerInfo = cocos2d::CCLabelBMFont::create("", "goldFont.fnt");
            m_headerInfo->setScale(0.45f);
            m_headerInfo->setPosition({winSize.width / 2.f, winSize.height - 46.f});
            m_mainLayer->addChild(m_headerInfo);

            auto bg = cocos2d::extension::CCScale9Sprite::create("square02b_001.png");
            bg->setColor({0, 0, 0});
            bg->setOpacity(95);
            bg->setContentSize({384.f, 165.f});
            bg->setPosition({winSize.width / 2.f, winSize.height / 2.f - 4.f});
            m_mainLayer->addChild(bg);

            m_scrollLayer = geode::ScrollLayer::create({380.f, 161.f});
            m_scrollLayer->setPosition({winSize.width / 2.f - 190.f, winSize.height / 2.f - 84.f});
            m_mainLayer->addChild(m_scrollLayer);

            auto bottomMenu = cocos2d::CCMenu::create();
            bottomMenu->setPosition({winSize.width / 2.f, 26.f});
            m_mainLayer->addChild(bottomMenu);

            auto addSpr = geode::ButtonSprite::create("+ Add Index", "goldFont.fnt", "GJ_button_01.png", 0.7f);
            auto addBtn = CCMenuItemSpriteExtra::create(addSpr, this, menu_selector(IndexManagerPopup::onAddClicked));
            addBtn->setPosition({-125.f, 0.f});
            bottomMenu->addChild(addBtn);

            auto syncSpr = geode::ButtonSprite::create("Sync & Merge", "goldFont.fnt", "GJ_button_02.png", 0.7f);
            auto syncBtn = CCMenuItemSpriteExtra::create(syncSpr, this, menu_selector(IndexManagerPopup::onSyncClicked));
            syncBtn->setPosition({0.f, 0.f});
            bottomMenu->addChild(syncBtn);

            auto browseSpr = geode::ButtonSprite::create("Browse Merged", "goldFont.fnt", "GJ_button_01.png", 0.7f);
            auto browseBtn = CCMenuItemSpriteExtra::create(browseSpr, this, menu_selector(IndexManagerPopup::onBrowseClicked));
            browseBtn->setPosition({128.f, 0.f});
            bottomMenu->addChild(browseBtn);

            refreshList();
            return true;
        }

        void refreshList() {
            auto& mgr = IndexManager::get();
            auto& sources = mgr.getSources();

            m_headerInfo->setString(fmt::format(
                "Active Indexes: {} / {}   |   Merged Mods Cached: {}",
                mgr.getActiveCount(),
                sources.size(),
                mgr.getAllMergedMods().size()
            ).c_str());

            m_scrollLayer->m_contentLayer->removeAllChildren();
            float rowHeight = 44.f;
            float totalHeight = std::max(161.f, rowHeight * static_cast<float>(sources.size()));
            m_scrollLayer->m_contentLayer->setContentSize({380.f, totalHeight});

            for (size_t i = 0; i < sources.size(); ++i) {
                auto const& src = sources[i];
                float yPos = totalHeight - (static_cast<float>(i) + 0.5f) * rowHeight;

                auto row = cocos2d::CCNode::create();
                row->setContentSize({380.f, rowHeight});
                row->setPosition({0.f, yPos - rowHeight / 2.f});

                auto rowBg = cocos2d::extension::CCScale9Sprite::create("square02b_001.png");
                rowBg->setColor(src.enabled ? cocos2d::ccColor3B{32, 48, 38} : cocos2d::ccColor3B{42, 32, 32});
                rowBg->setOpacity(190);
                rowBg->setContentSize({376.f, 40.f});
                rowBg->setPosition({190.f, rowHeight / 2.f});
                row->addChild(rowBg);

                std::string badge = src.type == IndexType::GitHubRepoList ? "[GitHub .txt]" : "[Geode API]";
                auto titleLbl = cocos2d::CCLabelBMFont::create(fmt::format("{} {}", src.name, badge).c_str(), "bigFont.fnt");
                titleLbl->setScale(0.38f);
                titleLbl->setAnchorPoint({0.f, 0.5f});
                titleLbl->setPosition({10.f, 28.f});
                row->addChild(titleLbl);

                auto urlLbl = cocos2d::CCLabelBMFont::create(src.url.c_str(), "chatFont.fnt");
                urlLbl->setScale(0.55f);
                urlLbl->setAnchorPoint({0.f, 0.5f});
                urlLbl->setPosition({10.f, 12.f});
                urlLbl->setColor({190, 200, 215});
                row->addChild(urlLbl);

                auto menu = cocos2d::CCMenu::create();
                menu->setPosition({0.f, 0.f});
                row->addChild(menu);

                auto toggleSpr = cocos2d::CCSprite::createWithSpriteFrameName(
                    src.enabled ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png"
                );
                toggleSpr->setScale(0.75f);
                auto toggleBtn = CCMenuItemSpriteExtra::create(toggleSpr, this, menu_selector(IndexManagerPopup::onToggleSource));
                toggleBtn->setUserObject("source-id", cocos2d::CCString::create(src.id));
                toggleBtn->setPosition({315.f, rowHeight / 2.f});
                menu->addChild(toggleBtn);

                auto delSpr = cocos2d::CCSprite::createWithSpriteFrameName("GJ_trashBtn_001.png");
                delSpr->setScale(0.65f);
                auto delBtn = CCMenuItemSpriteExtra::create(delSpr, this, menu_selector(IndexManagerPopup::onDeleteSource));
                delBtn->setUserObject("source-id", cocos2d::CCString::create(src.id));
                delBtn->setPosition({352.f, rowHeight / 2.f});
                menu->addChild(delBtn);

                m_scrollLayer->m_contentLayer->addChild(row);
            }

            m_scrollLayer->scrollToTop();
        }

        void onAddClicked(cocos2d::CCObject*) {
            AddIndexPopup::create([this]() {
                if (this->getParent()) {
                    this->refreshList();
                }
            })->show();
        }

        void onSyncClicked(cocos2d::CCObject*) {
            geode::Notification::create("Syncing all enabled indexes...", geode::NotificationIcon::Loading, 2.0f)->show();
            IndexManager::get().syncAllIndexes([this]() {
                geode::Notification::create(
                    fmt::format("Merged {} mods across active indexes!", IndexManager::get().getAllMergedMods().size()),
                    geode::NotificationIcon::Success,
                    2.5f
                )->show();
                if (this->getParent()) {
                    this->refreshList();
                }
            });
        }

        void onBrowseClicked(cocos2d::CCObject*) {
            MergedCatalogPopup::create()->show();
        }

        void onToggleSource(cocos2d::CCObject* sender) {
            auto node = static_cast<cocos2d::CCNode*>(sender);
            if (auto idStr = static_cast<cocos2d::CCString*>(node->getUserObject("source-id"))) {
                IndexManager::get().toggleSource(idStr->getCString());
                refreshList();
            }
        }

        void onDeleteSource(cocos2d::CCObject* sender) {
            auto node = static_cast<cocos2d::CCNode*>(sender);
            if (auto idStr = static_cast<cocos2d::CCString*>(node->getUserObject("source-id"))) {
                IndexManager::get().removeSource(idStr->getCString());
                refreshList();
            }
        }

    public:
        static IndexManagerPopup* create() {
            auto ret = new IndexManagerPopup();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };

} // namespace geode_indexes
