// Offline 1.5.5.2 save repair; not part of the runtime save path.
#include "tt/app/save_repair.hpp"
#include "tt/content/building_catalog.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/world/decorations.hpp"
#include <set>
#include <stdexcept>

namespace tt {
namespace {
struct LegacyProgressMapping {
    const char* oldFlag;
    const char* newFlag;
};

// 1.5.5.2 used step-based progress names. NAM-02 (931a927) replaced them with
// the current semantic names; this is the one-to-one replacement table for the
// flags a 1.5.5.2 save can contain.
constexpr LegacyProgressMapping legacyProgressMappings[] = {
    {"进度·区域00事件020·步骤040", "进度·大地图·蔡瑁剧情"},
    {"进度·区域00事件021·步骤037", "进度·大地图·曹操剧情"},
    {"进度·区域00事件026·步骤052", "进度·大地图·曹仁剧情"},
    {"进度·区域00事件031·步骤023", "进度·大地图·夏侯渊剧情"},
    {"进度·区域00事件032·步骤035", "进度·大地图·姜维剧情"},
    {"进度·区域00事件043·步骤029", "进度·大地图·张济剧情"},
    {"进度·区域00事件043·步骤030", "进度·大地图·张济剧情·其二"},
    {"进度·区域00事件045·步骤041", "进度·大地图·郭汜剧情"},
    {"进度·区域00事件051·步骤041", "进度·大地图·马超剧情·其二"},
    {"进度·区域00事件054·步骤027", "进度·大地图·曹植剧情"},
    {"进度·区域01事件089·步骤077", "进度·楼桑村-主街·张飞剧情·其二"},
    {"进度·区域01事件115·步骤024", "进度·楼桑村-主街·告示板剧情"},
    {"进度·区域02事件002·步骤030", "进度·钜鹿山-前山·张宝剧情"},
    {"进度·区域02事件006·步骤048", "进度·钜鹿山-密道·关羽剧情"},
    {"进度·区域03事件018·步骤056", "进度·徐州-主街·曹操剧情"},
    {"进度·区域03事件081·步骤016", "进度·徐州-主街·曹操剧情·其二"},
    {"进度·区域03事件081·步骤017", "进度·徐州-主街·曹操剧情·其二·其二"},
    {"进度·区域03事件099·步骤063", "进度·徐州-主街·曹操剧情·其三·其二"},
    {"进度·区域04事件018·步骤025", "进度·白马关-关道一·袁术剧情"},
    {"进度·区域05事件087·步骤021", "进度·荆州-主街·刘表剧情"},
    {"进度·区域05事件087·步骤022", "进度·荆州-主街·刘表剧情·其二"},
    {"进度·区域06事件081·步骤028", "进度·冀州-主街·袁绍剧情"},
    {"进度·区域06事件081·步骤029", "进度·冀州-主街·袁绍剧情·其二"},
    {"进度·区域08事件066·步骤002", "进度·夷陵村-村长家·对话推进"},
    {"进度·区域10事件067·步骤027", "进度·隆中村-草庐·孔明剧情"},
    {"进度·区域10事件081·步骤018", "进度·隆中村-村口·刘备剧情"},
    {"进度·区域14事件002·步骤000", "进度·剧情"},
    {"进度·区域14事件002·步骤012", "进度·剧情·其二"},
    {"进度·区域14事件018·步骤000", "进度·荆州大殿-大殿·剧情"},
    {"进度·区域14事件019·步骤000", "进度·荆州大殿-大殿·剧情·其二"},
    {"进度·区域14事件020·步骤000", "进度·荆州大殿-大殿·剧情·其三"},
    {"进度·区域18事件090·步骤023", "进度·柴桑-主街·孙权剧情·其二·其二·其二"},
    {"进度·区域21事件006·步骤034", "进度·江夏水寨-水寨三·黄忠剧情"},
    {"进度·区域23事件012·步骤031", "进度·夷陵洞窟-洞窟三·阿勇剧情"},
    {"进度·区域29事件006·步骤017", "进度·马腾墓-墓道一·战魂剧情"},
    {"进度·区域29事件011·步骤018", "进度·马腾墓-墓道二·马岱剧情"},
    {"进度·区域29事件113·步骤001", "进度·马腾墓-墓道四·进度标记"},
    {"进度·区域31事件008·步骤011", "进度·梦幻花谷-谷道三·孔明剧情"},
    {"进度·区域32事件009·步骤039", "进度·意识世界-境界7·妖兽剧情"},
    {"进度·区域33事件026·步骤017", "进度·天水山道-山道8·战斗"},
    {"进度·区域34事件012·步骤070", "进度·汉中决战-战场5·曹操剧情"},
    {"进度·区域39事件057·步骤067", "进度·王朗伏击-谷道7·姜维剧情"},
};

const LegacyProgressMapping* findLegacyMapping(const std::string& flag) {
    for (const auto& row : legacyProgressMappings)
        if (flag == row.oldFlag) return &row;
    return nullptr;
}
} // namespace

Json repairLegacySaveState(const Content& content, const Json& oldState, SaveRepairReport& report) {
    if (!oldState.is_object()) throw std::runtime_error("Legacy save state must be an object");
    const auto format = oldState.at("format").get<std::string>();
    if (format != "tunshi.world") throw std::runtime_error("Unsupported legacy save format: " + format);
    const auto version = oldState.at("version").get<unsigned>();
    if (version != 12) throw std::runtime_error("Unsupported legacy save version: " + std::to_string(version));

    ResourceBundle resources(content);
    const auto& identity = resources.identity();
    Json state = oldState;

    state["content"] = {{"bundle", identity}};
    if (state.contains("party") && state.at("party").is_object() && state.at("party").contains("content"))
        state["party"]["content"] = {{"bundle", identity}};

    const auto& inventoryDoc = resources.json("inventory.json");
    const size_t treasureCount = inventoryDoc.at("treasures").at("objects").size();
    const size_t groups = (treasureCount + 31) / 32;
    const auto& oldCollected = state.at("inventory").at("collected");
    if (!oldCollected.is_array()) throw std::runtime_error("Legacy inventory collected must be an array");
    std::vector<uint32_t> newGroups(groups, 0);
    for (size_t groupIndex = 0; groupIndex < oldCollected.size(); ++groupIndex) {
        const auto value = oldCollected.at(groupIndex).get<uint32_t>();
        for (size_t bit = 0; bit < 32; ++bit) {
            if (!(value & (uint32_t(1) << bit))) continue;
            const size_t treasureIndex = groupIndex * 32 + bit;
            if (treasureIndex >= treasureCount) {
                ++report.droppedTreasureBits;
                continue;
            }
            newGroups[treasureIndex / 32] |= uint32_t(1) << (treasureIndex % 32);
        }
    }
    Json collected = Json::array();
    for (const auto value : newGroups) collected.push_back(value);
    state["inventory"]["collected"] = std::move(collected);

    const auto& progressDoc = resources.json("progress_flags.json");
    std::set<std::string> known;
    for (const auto& flag : progressDoc.at("flags")) known.insert(flag.get<std::string>());
    const auto& oldFlags = state.at("field").at("progress_flags");
    if (!oldFlags.is_array()) throw std::runtime_error("Legacy progress flags must be an array");
    std::set<std::string> repaired;
    for (const auto& flag : oldFlags) {
        const auto name = flag.get<std::string>();
        if (known.count(name)) {
            repaired.insert(name);
            continue;
        }
        const auto* mapping = findLegacyMapping(name);
        if (!mapping) {
            report.droppedFlags.push_back(name);
            continue;
        }
        if (!known.count(mapping->newFlag))
            throw std::runtime_error("Legacy progress mapping target missing: " + std::string(mapping->newFlag));
        repaired.insert(mapping->newFlag);
        report.mappedFlags.push_back(name);
    }
    Json flags = Json::array();
    for (const auto& flag : repaired) flags.push_back(flag);
    state["field"]["progress_flags"] = std::move(flags);

    // Old building and scenery instance names were reworked with the story.
    // Keep only states the current catalog still declares; the story state is
    // already restored by the progress flags above.
    if (state.contains("field") && state.at("field").contains("buildings") &&
        state.at("field").at("buildings").is_object()) {
        const auto catalog = content.buildingCatalog();
        Json buildings = Json::object();
        for (const auto& row : state.at("field").at("buildings").items()) {
            const auto* instance = catalog->instance(row.key());
            if (!instance) {
                ++report.droppedBuildings;
                continue;
            }
            if (!row.value().is_object())
                throw std::runtime_error("Legacy building state must be an object: " + row.key());
            Json parts = Json::object();
            for (const auto& part : row.value().items()) {
                if (!instance->part(part.key())) {
                    ++report.droppedBuildingParts;
                    continue;
                }
                parts[part.key()] = part.value();
            }
            if (parts.empty())
                ++report.droppedBuildings;
            else
                buildings[row.key()] = std::move(parts);
        }
        state["field"]["buildings"] = std::move(buildings);
    }
    if (state.contains("field") && state.at("field").contains("visible_scene_objects") &&
        state.at("field").at("visible_scene_objects").is_array()) {
        Decorations decorations(content);
        Json visible = Json::array();
        for (const auto& row : state.at("field").at("visible_scene_objects")) {
            const auto name = row.get<std::string>();
            bool present = true;
            try {
                decorations.requireObject(name);
            } catch (const std::exception&) {
                present = false;
            }
            if (present)
                visible.push_back(name);
            else
                ++report.droppedSceneObjects;
        }
        state["field"]["visible_scene_objects"] = std::move(visible);
    }

    return state;
}
} // namespace tt
