#pragma once

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/string.hpp>
#include <matjson.hpp>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <sstream>
#include <regex>

namespace geode_indexes {

    enum class IndexType {
        GeodeAPI,
        GitHubRepoList
    };

    struct IndexSource {
        std::string id;
        std::string name;
        std::string url;
        IndexType type = IndexType::GeodeAPI;
        bool enabled = true;
    };

    struct ModVersionEntry {
        std::string modId;
        std::string modName;
        std::string developer;
        std::string version;
        std::string gdVersion;
        std::string downloadUrl;
        std::string sourceName;
        std::string description;
        bool isGitHubRelease = false;
    };

    struct MergedModEntry {
        std::string id;
        std::string name;
        std::string developer;
        std::string description;
        std::vector<ModVersionEntry> versions;
    };

    class IndexManager {
    private:
        std::vector<IndexSource> m_sources;
        std::unordered_map<std::string, MergedModEntry> m_mergedMods;
        std::vector<geode::async::TaskHolder<geode::utils::web::WebResponse>> m_activeTasks;
        bool m_isSyncing = false;

        IndexManager() {
            loadConfig();
        }

    public:
        static IndexManager& get() {
            static IndexManager instance;
            return instance;
        }

        void loadConfig() {
            m_sources.clear();
            auto saved = geode::Mod::get()->getSavedValue<matjson::Value>("index-sources");
            if (saved.isArray()) {
                for (auto const& item : saved.asArray().unwrap()) {
                    IndexSource src;
                    src.id = item["id"].asString().unwrapOr("");
                    src.name = item["name"].asString().unwrapOr("Unnamed Index");
                    src.url = item["url"].asString().unwrapOr("");
                    auto typeStr = item["type"].asString().unwrapOr("api");
                    src.type = (typeStr == "github") ? IndexType::GitHubRepoList : IndexType::GeodeAPI;
                    src.enabled = item["enabled"].asBool().unwrapOr(true);
                    if (!src.url.empty()) {
                        if (src.id.empty()) src.id = src.url;
                        m_sources.push_back(std::move(src));
                    }
                }
            }

            if (m_sources.empty()) {
                m_sources.push_back({
                    "official-geode",
                    "Official Geode Index",
                    "https://geode-sdk.org",
                    IndexType::GeodeAPI,
                    true
                });
                m_sources.push_back({
                    "open-geode-ir",
                    "Open Geode Index",
                    "https://open-geode.ir",
                    IndexType::GeodeAPI,
                    true
                });
                saveConfig();
            }
}
        void saveConfig() {
            std::vector<matjson::Value> arr;
            for (auto const& src : m_sources) {
                matjson::Value obj = matjson::makeObject({
                    {"id", src.id},
                    {"name", src.name},
                    {"url", src.url},
                    {"type", src.type == IndexType::GitHubRepoList ? "github" : "api"},
                    {"enabled", src.enabled}
                });
                arr.push_back(std::move(obj));
            }
            geode::Mod::get()->setSavedValue("index-sources", matjson::Value(std::move(arr)));
        }

        std::vector<IndexSource>& getSources() {
            return m_sources;
        }

        size_t getActiveCount() const {
            size_t count = 0;
            for (auto const& src : m_sources) {
                if (src.enabled) count++;
            }
            return count;
        }

        void addSource(std::string const& name, std::string url, IndexType type) {
            while (!url.empty() && (url.back() == '/' || url.back() == ' ')) {
                url.pop_back();
            }
            for (auto& existing : m_sources) {
                if (existing.url == url) {
                    existing.name = name.empty() ? existing.name : name;
                    existing.type = type;
                    existing.enabled = true;
                    saveConfig();
                    return;
                }
            }
            IndexSource src;
            src.id = fmt::format("idx-{}-{}", m_sources.size() + 1, std::hash<std::string>{}(url));
            src.name = name.empty() ? url : name;
            src.url = url;
            src.type = type;
            src.enabled = true;
            m_sources.push_back(std::move(src));
            saveConfig();
        }

        void removeSource(std::string const& id) {
            m_sources.erase(
                std::remove_if(m_sources.begin(), m_sources.end(), [&](IndexSource const& s) {
                    return s.id == id;
                }),
                m_sources.end()
            );
            saveConfig();
        }

        void toggleSource(std::string const& id) {
            for (auto& src : m_sources) {
                if (src.id == id) {
                    src.enabled = !src.enabled;
                    break;
                }
            }
            saveConfig();
        }

        std::vector<MergedModEntry> getAllMergedMods() const {
            std::vector<MergedModEntry> list;
            list.reserve(m_mergedMods.size());
            for (auto const& [_, entry] : m_mergedMods) {
                list.push_back(entry);
            }
            std::sort(list.begin(), list.end(), [](MergedModEntry const& a, MergedModEntry const& b) {
                return a.name < b.name;
            });
            return list;
        }

        std::vector<ModVersionEntry> getVersionsForMod(std::string const& modId) const {
            auto it = m_mergedMods.find(modId);
            if (it != m_mergedMods.end()) {
                return it->second.versions;
            }
            return {};
        }

        bool isSyncing() const {
            return m_isSyncing;
        }

        void upsertVersion(ModVersionEntry const& ver) {
            if (ver.modId.empty() || ver.downloadUrl.empty()) return;
            auto& mod = m_mergedMods[ver.modId];
            mod.id = ver.modId;
            if (!ver.modName.empty()) mod.name = ver.modName;
            if (mod.name.empty()) mod.name = ver.modId;
            if (!ver.developer.empty()) mod.developer = ver.developer;
            if (!ver.description.empty() && mod.description.empty()) mod.description = ver.description;

            for (auto const& existing : mod.versions) {
                if (existing.version == ver.version &&
                    existing.gdVersion == ver.gdVersion &&
                    existing.sourceName == ver.sourceName) {
                    return;
                }
            }
            mod.versions.push_back(ver);
            std::sort(mod.versions.begin(), mod.versions.end(), [](ModVersionEntry const& a, ModVersionEntry const& b) {
                return a.version > b.version;
            });
}
        void syncAllIndexes(geode::Function<void()> onComplete = nullptr) {
            m_mergedMods.clear();
            m_activeTasks.clear();
            m_isSyncing = true;

            size_t enabledCount = getActiveCount();
            if (enabledCount == 0) {
                m_isSyncing = false;
                if (onComplete) onComplete();
                return;
            }

            auto remaining = std::make_shared<size_t>(enabledCount);
            auto finishOne = [this, remaining, cb = std::move(onComplete)]() mutable {
                if (*remaining > 0) (*remaining)--;
                if (*remaining == 0) {
                    m_isSyncing = false;
                    if (cb) cb();
                }
            };

            for (auto const& src : m_sources) {
                if (!src.enabled) continue;

                if (src.type == IndexType::GeodeAPI) {
                    fetchGeodeApiIndex(src, [finishOne]() { finishOne(); });
                } else {
                    fetchGitHubTxtIndex(src, [finishOne]() { finishOne(); });
                }
            }
        }

        void fetchModVersionsLive(std::string const& modId, geode::Function<void(std::vector<ModVersionEntry>)> callback) {
            auto existing = getVersionsForMod(modId);
            std::vector<IndexSource> apiSources;
            for (auto const& src : m_sources) {
                if (src.enabled && src.type == IndexType::GeodeAPI) {
                    apiSources.push_back(src);
                }
            }

            if (apiSources.empty()) {
                if (callback) callback(existing);
                return;
            }

            auto pending = std::make_shared<size_t>(apiSources.size());
            auto sharedCb = std::make_shared<geode::Function<void(std::vector<ModVersionEntry>)>>(std::move(callback));

            for (auto const& src : apiSources) {
                std::string url = fmt::format("{}/v1/mods/{}", src.url, modId);
                auto req = geode::utils::web::WebRequest();
                req.userAgent("GeodeIndexes/1.0.0");

                m_activeTasks.emplace_back();
                m_activeTasks.back().spawn(
                    req.get(url),
                    [this, modId, srcName = src.name, baseUrl = src.url, pending, sharedCb](geode::utils::web::WebResponse res) {
                        if (res.ok()) {
                            auto jsonRes = res.json();
                            if (jsonRes.isOk()) {
                                parseSingleModJson(jsonRes.unwrap(), srcName, baseUrl);
                            }
                        }
                        if (*pending > 0) (*pending)--;
                        if (*pending == 0 && *sharedCb) {
                            (*sharedCb)(getVersionsForMod(modId));
                        }
                    }
                );
            }
        }

    private:
        static std::string extractGdVersionFromObj(matjson::Value const& verObj) {
            if (!verObj.contains("gd")) return "*";
            auto const& gdVal = verObj["gd"];
            if (gdVal.isString()) {
                return gdVal.asString().unwrapOr("*");
            }
            if (gdVal.isObject()) {
                if (gdVal.contains("android")) {
                    auto s = gdVal["android"].asString().unwrapOr("");
                    if (!s.empty()) return s;
                }
                if (gdVal.contains("win")) {
                    auto s = gdVal["win"].asString().unwrapOr("");
                    if (!s.empty()) return s;
                }
                for (auto const& [k, v] : gdVal) {
                    if (v.isString()) return v.asString().unwrapOr("*");
                }
            }
            return "*";
        }

        static std::string detectGdVersionFromText(std::string const& text) {
            static const std::regex gdRegex(R"(\b2\.\d{3,4}\b)");
            std::smatch match;
            if (std::regex_search(text, match, gdRegex)) {
                return match.str(0);
            }
            return "*";
        }

        void parseSingleModJson(matjson::Value const& root, std::string const& sourceName, std::string const& baseUrl) {
            matjson::Value payload = root.contains("payload") ? root["payload"] : root;
            if (!payload.isObject()) return;

            std::string modId = payload["id"].asString().unwrapOr("");
            if (modId.empty()) return;

            std::string devName = "Unknown";
            if (payload.contains("developers") && payload["developers"].isArray()) {
                auto devs = payload["developers"].asArray().unwrap();
                if (!devs.empty()) {
                    devName = devs[0]["display_name"].asString().unwrapOr(
                        devs[0]["username"].asString().unwrapOr("Unknown")
                    );
                }
            } else if (payload.contains("developer") && payload["developer"].isString()) {
                devName = payload["developer"].asString().unwrapOr("Unknown");
            }

            std::string modName = modId;
            std::string desc = payload["description"].asString().unwrapOr("");

            if (payload.contains("versions") && payload["versions"].isArray()) {
                for (auto const& v : payload["versions"].asArray().unwrap()) {
                    std::string verStr = v["version"].asString().unwrapOr("");
                    if (verStr.empty()) continue;
                    std::string vName = v["name"].asString().unwrapOr(modName);
                    if (!vName.empty()) modName = vName;

                    std::string dlUrl = v["download_link"].asString().unwrapOr("");
                    if (dlUrl.empty()) {
                        dlUrl = fmt::format("{}/v1/mods/{}/versions/{}/download", baseUrl, modId, verStr);
                    }

                    ModVersionEntry entry;
                    entry.modId = modId;
                    entry.modName = modName;
                    entry.developer = devName;
                    entry.version = verStr;
                    entry.gdVersion = extractGdVersionFromObj(v);
                    entry.downloadUrl = dlUrl;
                    entry.sourceName = sourceName;
                    entry.description = v["description"].asString().unwrapOr(desc);
                    upsertVersion(entry);
                }
            }
}
        void fetchGeodeApiIndex(IndexSource const& src, geode::Function<void()> onDone) {
            std::string url = fmt::format("{}/v1/mods?per_page=100&platform=android64", src.url);
            auto req = geode::utils::web::WebRequest();
            req.userAgent("GeodeIndexes/1.0.0");

            auto sharedDone = std::make_shared<geode::Function<void()>>(std::move(onDone));

            m_activeTasks.emplace_back();
            m_activeTasks.back().spawn(
                req.get(url),
                [this, src, sharedDone](geode::utils::web::WebResponse res) {
                    if (res.ok()) {
                        auto jsonRes = res.json();
                        if (jsonRes.isOk()) {
                            auto root = jsonRes.unwrap();
                            matjson::Value dataArr;
                            if (root.contains("payload") && root["payload"].contains("data")) {
                                dataArr = root["payload"]["data"];
                            } else if (root.contains("data")) {
                                dataArr = root["data"];
                            }

                            if (dataArr.isArray()) {
                                for (auto const& modObj : dataArr.asArray().unwrap()) {
                                    parseSingleModJson(modObj, src.name, src.url);
                                }
                            }
                        }
                    } else {
                        geode::log::warn("Failed to fetch index {}: HTTP {}", src.url, res.code());
                    }
                    if (*sharedDone) (*sharedDone)();
                }
            );
        }

        static std::pair<std::string, std::string> parseOwnerRepoFromUrl(std::string const& url) {
            std::string clean = url;
            auto ghPos = clean.find("://github.com");
            if (ghPos != std::string::npos) {
                clean = clean.substr(ghPos + 11);
            }
            while (!clean.empty() && (clean.back() == '/' || clean.back() == ' ')) {
                clean.pop_back();
            }
            if (clean.ends_with(".git")) {
                clean = clean.substr(0, clean.size() - 4);
            }
            auto slash = clean.find('/');
            if (slash == std::string::npos) return {"", ""};
            std::string owner = clean.substr(0, slash);
            std::string rest = clean.substr(slash + 1);
            auto nextSlash = rest.find('/');
            std::string repo = (nextSlash == std::string::npos) ? rest : rest.substr(0, nextSlash);
            return {owner, repo};
        }

        void fetchGitHubTxtIndex(IndexSource const& src, geode::Function<void()> onDone) {
            auto sharedDone = std::make_shared<geode::Function<void()>>(std::move(onDone));

            if (src.url.ends_with(".txt")) {
                auto req = geode::utils::web::WebRequest();
                req.userAgent("GeodeIndexes/1.0.0");
                m_activeTasks.emplace_back();
                m_activeTasks.back().spawn(
                    req.get(src.url),
                    [this, srcName = src.name, sharedDone](geode::utils::web::WebResponse res) {
                        if (res.ok()) {
                            parseTxtRepoList(res.string().unwrapOr(""), srcName, sharedDone);
                        } else if (*sharedDone) {
                            (*sharedDone)();
                        }
                    }
                );
                return;
            }

            auto [owner, repo] = parseOwnerRepoFromUrl(src.url);
            if (owner.empty() || repo.empty()) {
                if (*sharedDone) (*sharedDone)();
                return;
            }

            std::string apiTreeUrl = fmt::format("https://api.://github.comrepos/{}/{}/git/trees/HEAD?recursive=1", owner, repo);
            auto req = geode::utils::web::WebRequest();
            req.userAgent("GeodeIndexes/1.0.0");

            m_activeTasks.emplace_back();
            m_activeTasks.back().spawn(
                req.get(apiTreeUrl),
                [this, owner, repo, srcName = src.name, sharedDone](geode::utils::web::WebResponse res) {
                    std::vector<std::string> txtPaths;
                    if (res.ok()) {
                        auto jsonRes = res.json();
                        if (jsonRes.isOk()) {
                            auto root = jsonRes.unwrap();
                            if (root.contains("tree") && root["tree"].isArray()) {
                                for (auto const& item : root["tree"].asArray().unwrap()) {
                                    std::string path = item["path"].asString().unwrapOr("");
                                    std::string type = item["type"].asString().unwrapOr("");
                                    if (type == "blob" && path.ends_with(".txt")) {
                                        txtPaths.push_back(path);
                                    }
                                }
                            }
                        }
                    }

                    if (txtPaths.empty()) {
                        txtPaths.push_back("mods.txt");
                    }

                    auto remainingTxt = std::make_shared<size_t>(txtPaths.size());
                    auto combinedRepos = std::make_shared<std::unordered_set<std::string>>();

                    for (auto const& path : txtPaths) {
                        std::string rawUrl = fmt::format("https://githubusercontent.com{}/{}/HEAD/{}", owner, repo, path);
                        auto txtReq = geode::utils::web::WebRequest();
                        txtReq.userAgent("GeodeIndexes/1.0.0");

                        m_activeTasks.emplace_back();
                        m_activeTasks.back().spawn(
                            txtReq.get(rawUrl),
                            [this, srcName, remainingTxt, combinedRepos, sharedDone](geode::utils::web::WebResponse txtRes) {
                                if (txtRes.ok()) {
                                    std::istringstream iss(txtRes.string().unwrapOr(""));
                                    std::string line;
                                    while (std::getline(iss, line)) {
                                        std::string trimmed = geode::utils::string::trim(line);
                                        if (trimmed.empty() || trimmed.starts_with('#') || trimmed.starts_with("//")) {
                                            continue;
                                        }
                                        auto [rOwner, rRepo] = parseOwnerRepoFromUrl(trimmed);
                                        if (!rOwner.empty() && !rRepo.empty()) {
                                            combinedRepos->insert(fmt::format("{}/{}", rOwner, rRepo));
                                        }
                                    }
                                }

                                if (*remainingTxt > 0) (*remainingTxt)--;
                                if (*remainingTxt == 0) {
                                    if (combinedRepos->empty()) {
                                        if (*sharedDone) (*sharedDone)();
                                        return;
                                    }
                                    fetchReleasesForGitHubRepos(*combinedRepos, srcName, sharedDone);
                                }
                            }
                        );
                    }
                }
            );
}
        void parseTxtRepoList(
            std::string const& content,
            std::string const& srcName,
            std::shared_ptr<geode::Function<void()>> sharedDone
        ) {
            std::unordered_set<std::string> repos;
            std::istringstream iss(content);
            std::string line;
            while (std::getline(iss, line)) {
                std::string trimmed = geode::utils::string::trim(line);
                if (trimmed.empty() || trimmed.starts_with('#') || trimmed.starts_with("//")) continue;
                auto [rOwner, rRepo] = parseOwnerRepoFromUrl(trimmed);
                if (!rOwner.empty() && !rRepo.empty()) {
                    repos.insert(fmt::format("{}/{}", rOwner, rRepo));
                }
            }

            if (repos.empty()) {
                if (*sharedDone) (*sharedDone)();
                return;
            }
            fetchReleasesForGitHubRepos(repos, srcName, sharedDone);
        }

        void fetchReleasesForGitHubRepos(
            std::unordered_set<std::string> const& repos,
            std::string const& srcName,
            std::shared_ptr<geode::Function<void()>> sharedDone
        ) {
            auto remainingRepos = std::make_shared<size_t>(repos.size());

            for (auto const& ownerRepo : repos) {
                std::string relUrl = fmt::format("https://github.com{}/releases?per_page=20", ownerRepo);
                auto req = geode::utils::web::WebRequest();
                req.userAgent("GeodeIndexes/1.0.0");

                auto slash = ownerRepo.find('/');
                std::string devName = ownerRepo.substr(0, slash);
                std::string repoName = ownerRepo.substr(slash + 1);

                m_activeTasks.emplace_back();
                m_activeTasks.back().spawn(
                    req.get(relUrl),
                    [this, ownerRepo, devName, repoName, srcName, remainingRepos, sharedDone](geode::utils::web::WebResponse res) {
                        if (res.ok()) {
                            auto jsonRes = res.json();
                            if (jsonRes.isOk() && jsonRes.unwrap().isArray()) {
                                for (auto const& rel : jsonRes.unwrap().asArray().unwrap()) {
                                    std::string tag = rel["tag_name"].asString().unwrapOr("v1.0.0");
                                    std::string body = rel["body"].asString().unwrapOr("");
                                    std::string relName = rel["name"].asString().unwrapOr("");
                                    if (!rel.contains("assets") || !rel["assets"].isArray()) continue;

                                    for (auto const& asset : rel["assets"].asArray().unwrap()) {
                                        std::string assetName = asset["name"].asString().unwrapOr("");
                                        std::string dlUrl = asset["browser_download_url"].asString().unwrapOr("");
                                        if (!assetName.ends_with(".geode") || dlUrl.empty()) continue;

                                        std::string modId = assetName.substr(0, assetName.size() - 6);
                                        if (modId.empty()) {
                                            modId = fmt::format("{}.{}", devName, repoName);
                                        }

                                        std::string detectedGd = detectGdVersionFromText(relName + " " + body);

                                        ModVersionEntry entry;
                                        entry.modId = modId;
                                        entry.modName = repoName;
                                        entry.developer = devName;
                                        entry.version = tag;
                                        entry.gdVersion = detectedGd;
                                        entry.downloadUrl = dlUrl;
                                        entry.sourceName = fmt::format("GitHub ({})", srcName);
                                        entry.description = body;
                                        entry.isGitHubRelease = true;
                                        upsertVersion(entry);
                                    }
                                }
                            }
                        }

                        if (*remainingRepos > 0) (*remainingRepos)--;
                        if (*remainingRepos == 0 && *sharedDone) {
                            (*sharedDone)();
                        }
                    }
                );
            }
        }
    };

} // namespace geode_indexes
