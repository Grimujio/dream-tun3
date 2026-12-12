// Offline 1.5.5.2 save repair; not part of the runtime save path.
#include "tt/app/save_repair.hpp"
#include "tt/characters/party_roster.hpp"
#include "tt/content/building_catalog.hpp"
#include "tt/content/story_catalog.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/rules/combat.hpp"
#include "tt/world/decorations.hpp"
#include <map>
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

struct LegacyTreasureFlag {
    const char* id;
    unsigned flag;
};

// 1.5.5.2 indexed the 43-word collected bitmap by the original global
// collection flag, not by the current inventory object order. This table is
// the historical id -> flag mapping; it stays in the offline repair so the
// runtime inventory remains single-track.
// clang-format off
constexpr LegacyTreasureFlag legacyTreasureFlags[] = {
    {"楼桑村/村外·42", 32},
    {"楼桑村/民居·68", 33},
    {"楼桑村/刘备宅·148", 34},
    {"楼桑村/刘备宅·137", 35},
    {"楼桑村/刘备宅·164", 36},
    {"钜鹿山/前山·74", 64},
    {"钜鹿山/前山·167", 65},
    {"钜鹿山/前山·534", 66},
    {"钜鹿山/密道·275", 67},
    {"徐州/街市·27", 96},
    {"徐州/朝堂·25", 97},
    {"徐州/朝堂·71", 98},
    {"徐州/民居·26", 99},
    {"白马关/关道三·228", 128},
    {"白马关/关道三·266", 129},
    {"白马关/关道四·92", 130},
    {"白马关/关道四·387", 131},
    {"白马关/关道一·74", 132},
    {"白马关/关道一·68", 133},
    {"白马关/关道一·166", 134},
    {"白马关/关道一·209", 135},
    {"白马关/关道一·555", 136},
    {"白马关/关道二·32", 137},
    {"白马关/关道五·718", 138},
    {"白马关/关道五·764", 139},
    {"白马关/关道六·235", 140},
    {"白马关/关道六·236", 141},
    {"白马关/关道六·299", 142},
    {"白马关/关道六·300", 143},
    {"白马关/关道六·483", 144},
    {"白马关/关道六·502", 145},
    {"荆州/民居·24", 160},
    {"荆州/民居二·26", 161},
    {"荆州/民居三·41", 162},
    {"冀州/民居二·41", 192},
    {"冀州/西关·27", 193},
    {"冀州/西关·23", 194},
    {"夷陵村/民居·32", 256},
    {"夷陵村/民居二·71", 257},
    {"困龙谷/谷道二·370", 288},
    {"困龙谷/谷道二·470", 289},
    {"困龙谷/谷道二·472", 290},
    {"困龙谷/谷道二·692", 291},
    {"困龙谷/谷道二·693", 292},
    {"隆中村/草庐·21", 320},
    {"隆中村/草庐·28", 321},
    {"隆中村/迷幻穴·31", 322},
    {"新野/民居二·60", 352},
    {"新野/民居二·61", 353},
    {"新野/民居三·23", 354},
    {"居阳村/民居·28", 384},
    {"居阳村/司马徽宅·61", 385},
    {"荆州围城/山道6·71", 416},
    {"荆州围城/山道6·56", 417},
    {"荆州围城/山道5·56", 418},
    {"荆州围城/山道7·71", 419},
    {"荆州围城/山道7·88", 420},
    {"荆州围城/山道3·183", 421},
    {"荆州围城/山道3·184", 422},
    {"荆州围城/山道3·231", 423},
    {"荆州围城/山道3·209", 424},
    {"荆州围城/山道8·156", 425},
    {"荆州大殿/大殿·123", 448},
    {"荆州大殿/大殿·156", 449},
    {"荆州大殿/大殿·455", 450},
    {"荆州大殿/大殿·457", 451},
    {"荆州大殿/大殿·494", 452},
    {"荆州大殿/大殿·496", 453},
    {"荆州大殿/大殿·2148", 454},
    {"荆州大殿/大殿·2164", 455},
    {"迷幻穴/洞窟4·84", 480},
    {"迷幻穴/洞窟4·85", 481},
    {"迷幻穴/洞窟4·86", 482},
    {"迷幻穴/洞窟4·87", 483},
    {"迷幻穴/洞窟4·88", 484},
    {"吕布营地/营地一·96", 512},
    {"吕布营地/营地一·482", 513},
    {"吕布营地/营地一·427", 514},
    {"吕布营地/营地一·1003", 515},
    {"吕布营地/营地二·237", 516},
    {"吕布营地/营地二·374", 517},
    {"吕布营地/营地二·620", 518},
    {"博望坡/山道一·131", 544},
    {"博望坡/山道一·547", 545},
    {"博望坡/山道一·221", 546},
    {"博望坡/山道二·62", 547},
    {"博望坡/山道二·355", 548},
    {"博望坡/山道二·599", 549},
    {"博望坡/山道三·524", 550},
    {"博望坡/山道三·526", 551},
    {"柴桑/议事厅·61", 576},
    {"柴桑/民居·27", 577},
    {"柴桑/民居·61", 578},
    {"长沙/王氏宅·26", 608},
    {"长沙/民居·23", 609},
    {"长沙/民居二·23", 610},
    {"襄阳/民居·61", 640},
    {"襄阳/民居二·26", 641},
    {"江夏水寨/水寨一·820", 672},
    {"江夏水寨/水寨一·821", 673},
    {"江夏水寨/水寨一·515", 674},
    {"江夏水寨/水寨二·924", 675},
    {"江夏水寨/水寨二·140", 676},
    {"江夏水寨/水寨三·547", 677},
    {"江夏水寨/水寨三·139", 678},
    {"江夏水寨/水寨三·571", 679},
    {"左慈洞府/洞府·142", 704},
    {"左慈洞府/洞府·144", 705},
    {"左慈洞府/内府·656", 706},
    {"左慈洞府/内府·658", 707},
    {"左慈洞府/内府·721", 708},
    {"左慈洞府/内府·698", 709},
    {"左慈洞府/内府·700", 710},
    {"左慈洞府/石门·423", 711},
    {"左慈洞府/石门·487", 712},
    {"夷陵洞窟/洞窟一·449", 736},
    {"夷陵洞窟/洞窟一·451", 737},
    {"夷陵洞窟/洞窟一·511", 738},
    {"夷陵洞窟/洞窟一·512", 739},
    {"夷陵洞窟/洞窟一·616", 740},
    {"夷陵洞窟/洞窟二·636", 741},
    {"夷陵洞窟/洞窟三·498", 742},
    {"汉中关/关道一·604", 768},
    {"汉中关/关道一·1262", 769},
    {"汉中关/关道一·1285", 770},
    {"汉中关/关道一·1681", 771},
    {"汉中关/关道一·2045", 772},
    {"汉中关/关道一·2130", 773},
    {"汉中关/关道一·1857", 774},
    {"汉中关/关道一·2910", 775},
    {"绵竹关/民居·76", 800},
    {"绵竹关/民居·113", 801},
    {"涪水/民居二·23", 832},
    {"涪水/民居二·28", 833},
    {"涪水/民居三·40", 834},
    {"涪水/民居三·94", 835},
    {"汉中/华佗医馆·60", 864},
    {"汉中/华佗医馆·97", 865},
    {"汉中/民居二·27", 866},
    {"汉中/野外·26", 867},
    {"继安村/民居·21", 896},
    {"继安村/民居二·78", 897},
    {"马腾墓/墓道一·163", 928},
    {"马腾墓/墓道一·172", 929},
    {"马腾墓/墓道四·161", 930},
    {"马腾墓/墓道四·440", 931},
    {"马腾墓/墓道四·442", 932},
    {"马腾墓/墓道四·945", 933},
    {"马腾墓/墓道四·1020", 934},
    {"马腾墓/墓道五·171", 935},
    {"马腾墓/墓道五·429", 936},
    {"马腾墓/墓道五·643", 937},
    {"马腾墓/墓道五·1018", 938},
    {"百灵山/山道一·81", 960},
    {"百灵山/山道一·659", 961},
    {"百灵山/山道二·218", 962},
    {"百灵山/山道二·280", 963},
    {"百灵山/山道六·62", 964},
    {"百灵山/山道六·133", 965},
    {"百灵山/山道八·117", 966},
    {"百灵山/山道八·103", 967},
    {"梦幻花谷/谷道一·122", 992},
    {"梦幻花谷/谷道一·754", 993},
    {"梦幻花谷/谷道一·1116", 994},
    {"梦幻花谷/谷道二·411", 995},
    {"梦幻花谷/谷道二·571", 996},
    {"梦幻花谷/谷道二·1017", 997},
    {"梦幻花谷/谷道三·290", 998},
    {"梦幻花谷/谷道三·121", 999},
    {"梦幻花谷/谷道三·140", 1000},
    {"梦幻花谷/谷道三·1303", 1001},
    {"梦幻花谷/谷道三·1236", 1002},
    {"意识世界/境界2·23", 1024},
    {"意识世界/境界2·25", 1025},
    {"意识世界/境界4·163", 1026},
    {"意识世界/境界4·222", 1027},
    {"意识世界/境界5·339", 1028},
    {"意识世界/境界8·62", 1029},
    {"意识世界/境界8·118", 1030},
    {"意识世界/境界9·29", 1031},
    {"意识世界/境界9·55", 1032},
    {"意识世界/境界9·109", 1033},
    {"天水山道/山道8·34", 1056},
    {"天水山道/山道8·36", 1057},
    {"天水山道/山道8·32", 1058},
    {"天水山道/山道8·52", 1059},
    {"天水山道/山道8·53", 1060},
    {"天水山道/山道8·55", 1061},
    {"天水山道/山道8·66", 1062},
    {"汉中决战/战场1·420", 1088},
    {"汉中决战/战场4·704", 1089},
    {"汉中决战/战场4·817", 1090},
    {"汉中决战/战场3·460", 1091},
    {"汉中决战/战场3·573", 1092},
    {"汉中决战/战场5·450", 1093},
    {"天水/民居·27", 1120},
    {"天水/民居三·60", 1121},
    {"天水/民居三·61", 1122},
    {"安定/民居·25", 1152},
    {"安定/民居·62", 1153},
    {"安定/民居二·41", 1154},
    {"街亭/马钧宅·32", 1184},
    {"街亭/马钧宅·78", 1185},
    {"长安/民居·23", 1216},
    {"长安/民居二·41", 1217},
    {"长安/铁门峡·41", 1218},
    {"王朗伏击/谷道7·215", 1248},
    {"王朗伏击/谷道4·117", 1249},
    {"王朗伏击/谷道5·120", 1250},
    {"王朗伏击/谷道6·107", 1251},
    {"王朗伏击/谷道1·33", 1252},
    {"王朗伏击/谷道1·176", 1253},
    {"王朗伏击/谷道2·202", 1254},
    {"四机关迷宫/入口·60", 1280},
    {"四机关迷宫/通道五·83", 1281},
    {"四机关迷宫/通道三·74", 1282},
    {"四机关迷宫/通道三·76", 1283},
    {"四机关迷宫/通道六·50", 1284},
    {"四机关迷宫/通道三·187", 1285},
    {"最后城关/城关七·22", 1312},
    {"最后城关/城关七·35", 1313},
    {"最后城关/城关一·108", 1314},
    {"最后城关/城关五·151", 1315},
    {"最后城关/城关三·69", 1316},
    {"最后城关/城关六·51", 1317},
    {"洛阳/决战·228", 1344},
    {"洛阳/决战·698", 1345},
    {"洛阳/决战·1126", 1346},
    {"洛阳/决战·1484", 1347},
    {"洛阳/决战·2250", 1348},
    {"洛阳/决战·2401", 1349},
    {"洛阳/决战·1846", 1350},
};
// clang-format on

const LegacyProgressMapping* findLegacyMapping(const std::string& flag) {
    for (const auto& row : legacyProgressMappings)
        if (flag == row.oldFlag) return &row;
    return nullptr;
}

void normalizeNextCycleParty(const Content& content, Json& state, SaveRepairReport& report) {
    const auto playthrough = state.contains("playthrough") ? state.at("playthrough").get<unsigned>() : 1u;
    if(playthrough < 2) return;
    CombatRules rules(content.combatCatalog());
    PartyRoster carried(rules, content.storyCatalog()->partyRoles().size());
    carried.decode(state.at("party"));
    for(const auto& entry : carried.snapshot().records)
        if(entry.second.hp != entry.second.maxHp || entry.second.mp != entry.second.maxMp) ++report.partyMembersHealed;
    PartyRoster repaired(rules, carried.formationCapacity());
    repaired.startNextCycle(carried);
    // Departed generals keep their records. Only the formation determines membership.
    for(const auto id : repaired.snapshot().formation)
        if(id && !carried.inParty(id)) ++report.partyMembersAdded;
    state["party"] = repaired.encode();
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
    const auto& treasureRows = inventoryDoc.at("treasures").at("objects");
    const size_t treasureCount = treasureRows.size();
    const size_t groups = (treasureCount + 31) / 32;
    std::set<std::string> currentTreasureIds;
    std::map<unsigned, size_t> legacyFlagToIndex;
    for(size_t index = 0; index < treasureCount; ++index) {
        const auto id = treasureRows.at(index).at("id").get<std::string>();
        currentTreasureIds.insert(id);
        for(const auto& row : legacyTreasureFlags) {
            if(id != row.id) continue;
            if(!legacyFlagToIndex.emplace(row.flag, index).second)
                throw std::runtime_error("Duplicate legacy treasure flag: " + id);
            break;
        }
    }
    for(const auto& row : legacyTreasureFlags)
        if(!currentTreasureIds.count(row.id))
            throw std::runtime_error("Legacy treasure mapping target missing: " + std::string(row.id));
    const auto& oldCollected = state.at("inventory").at("collected");
    if (!oldCollected.is_array()) throw std::runtime_error("Legacy inventory collected must be an array");
    constexpr size_t legacyCollectedWords = 43;
    const bool legacyCollected = oldCollected.size() == legacyCollectedWords;
    if(!legacyCollected && oldCollected.size() != groups)
        throw std::runtime_error("Inventory collected shape mismatch");
    std::vector<uint32_t> newGroups(groups, 0);
    for(size_t groupIndex = 0; groupIndex < oldCollected.size(); ++groupIndex) {
        const auto value = oldCollected.at(groupIndex).get<uint32_t>();
        if(!legacyCollected) {
            newGroups[groupIndex] = groupIndex + 1 == groups && treasureCount % 32
                                        ? value & ((uint32_t(1) << (treasureCount % 32)) - 1)
                                        : value;
            continue;
        }
        for(size_t bit = 0; bit < 32; ++bit) {
            if (!(value & (uint32_t(1) << bit))) continue;
            const auto found = legacyFlagToIndex.find(unsigned(groupIndex * 32 + bit));
            if(found == legacyFlagToIndex.end()) {
                ++report.droppedTreasureBits;
                continue;
            }
            newGroups[found->second / 32] |= uint32_t(1) << (found->second % 32);
        }
    }
    Json collected = Json::array();
    for (const auto value : newGroups) collected.push_back(value);
    state["inventory"]["collected"] = std::move(collected);
    normalizeNextCycleParty(content, state, report);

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
