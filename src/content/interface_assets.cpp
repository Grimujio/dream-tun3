#include "tt/content/interface_assets.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/inventory/equipment_upgrade.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
uint16_t tileReference(const Json& value, unsigned span, const char* location) {
    try {
        return uint16_t(json_checks::bounded(value, interfaceTileCapacity - span));
    } catch(const json_checks::InvalidValue&) { throw std::runtime_error(std::string("Invalid ") + location); }
}

template <size_t N> std::array<uint16_t, N> tileArray(const Json& value, const char* location) {
    if(!value.is_array() || value.size() != N) throw std::runtime_error(std::string("Invalid ") + location);
    std::array<uint16_t, N> result{};
    for(size_t i = 0; i < N; ++i) result[i] = tileReference(value.at(i), 1, location);
    return result;
}
TileCell tileCell(const Json& value, const char* location) {
    if(!value.is_array() || value.size() != 5) throw std::runtime_error(std::string("Invalid ") + location);
    TileCell cell;
    if(!value.at(0).is_null()) cell.tile = tileReference(value.at(0), 1, location);
    cell.paletteBank = uint8_t(json_checks::bounded(value.at(1), 3));
    for(size_t i = 0; i < 3; ++i)
        if(!value.at(2 + i).is_boolean()) throw std::runtime_error(std::string("Invalid ") + location);
    cell.flipX = value.at(2).get<bool>();
    cell.flipY = value.at(3).get<bool>();
    cell.foreground = value.at(4).get<bool>();
    return cell;
}
template <size_t N> std::array<TileCell, N> cellArray(const Json& value, const char* location) {
    if(!value.is_array() || value.size() != N) throw std::runtime_error(std::string("Invalid ") + location);
    std::array<TileCell, N> result{};
    for(size_t i = 0; i < N; ++i) result[i] = tileCell(value.at(i), location);
    return result;
}
template <size_t N> std::array<uint32_t, N> glyphArray(const Json& value, const char* location) {
    if(!value.is_array() || value.size() != N) throw std::runtime_error(std::string("Invalid ") + location);
    std::array<uint32_t, N> result{};
    for(size_t i = 0; i < N; ++i) result[i] = uint32_t(json_checks::bounded(value.at(i), 0x10ffff));
    return result;
}
template <size_t N> std::array<int, N> coordinateArray(const Json& value, const char* location) {
    if(!value.is_array() || value.size() != N) throw std::runtime_error(std::string("Invalid ") + location);
    std::array<int, N> result{};
    for(size_t i = 0; i < N; ++i) {
        if(!value.at(i).is_number_integer() ||
           (value.at(i).is_number_unsigned() && value.at(i).get<uint64_t>() > 1048576))
            throw std::runtime_error(std::string("Invalid ") + location);
        const auto number = value.at(i).get<int64_t>();
        if(number < -1048576 || number > 1048576) throw std::runtime_error(std::string("Invalid ") + location);
        result[i] = int(number);
    }
    return result;
}
void checkPixelIndices(const std::vector<uint8_t>& pixels, const std::string& location) {
    if(std::any_of(pixels.begin(), pixels.end(), [](uint8_t value) { return value >= 16; }))
        throw std::runtime_error("Invalid palette index in " + location);
}
void checkTileSpan(unsigned start, unsigned span, const char* location) {
    if(start + span > interfaceTileCapacity) throw std::runtime_error(std::string("Invalid ") + location);
}
void checkPanelOffset(int offset, unsigned width, size_t cells, const char* location) {
    if(offset < 0 || offset % 2 || size_t(offset / 2) + width > cells)
        throw std::runtime_error(std::string("Invalid ") + location);
}

template <size_t N> std::array<uint32_t, N> colorArray(const Json& value, const char* location) {
    if(!value.is_array() || value.size() != N) throw std::runtime_error(std::string("Invalid ") + location);
    std::array<uint32_t, N> result{};
    for(size_t i = 0; i < N; ++i) result[i] = uint32_t(json_checks::bounded(value.at(i), 0xffffffff));
    return result;
}
std::vector<uint32_t> glyphList(const Json& value, const char* location, size_t maximum = 64) {
    if(!value.is_array() || value.size() > maximum) throw std::runtime_error(std::string("Invalid ") + location);
    std::vector<uint32_t> result;
    result.reserve(value.size());
    for(const auto& glyph : value) result.push_back(uint32_t(json_checks::bounded(glyph, 0x10ffff)));
    return result;
}
std::vector<std::vector<uint32_t>> glyphLists(const Json& value, const char* location, size_t count, size_t width) {
    if(!value.is_array() || value.size() != count) throw std::runtime_error(std::string("Invalid ") + location);
    std::vector<std::vector<uint32_t>> result;
    result.reserve(count);
    for(const auto& row : value) {
        if(width && (!row.is_array() || row.size() != width))
            throw std::runtime_error(std::string("Invalid ") + location);
        result.push_back(glyphList(row, location));
    }
    return result;
}
CharacterInterface decodeCharacterInterface(const Json& ui) {
    json_checks::fields(
        ui, { "format", "file", "name_glyphs", "battle_name_background", "shop_spacing", "record_spacing" });
    if(ui.at("format") != "rgba8") throw std::runtime_error("Unsupported character interface format");
    CharacterInterface result;
    result.file = ui.at("file").get<std::string>();
    result.nameGlyphs = glyphArray<2>(ui.at("name_glyphs"), "character name glyphs");
    result.battleNameBackground = uint16_t(json_checks::bounded(ui.at("battle_name_background"), 63));
    result.shopSpacing = uint16_t(json_checks::bounded(ui.at("shop_spacing"), 255));
    result.recordSpacing = uint16_t(json_checks::bounded(ui.at("record_spacing"), 255));
    return result;
}
} // namespace

InterfaceAssets::InterfaceAssets(const Content& content) : characterResources(content.characterResources()) {
    const ResourceBundle resources(content);
    const auto definitions = resources.jsonDocument("interface.json");
    json_checks::fields(*definitions, { "schema", "menu", "shop", "tactics", "key_names", "skill_names", "prompts",
                                        "battle", "treasure" });
    if(json_checks::bounded(definitions->at("schema"), 2) != 2)
        throw std::runtime_error("Unsupported interface schema");

    const auto& menu = definitions->at("menu");
    json_checks::fields(menu, { "palette",        "labels",          "root_map",      "status",         "small_digits",
                                "actions",        "description",     "equipment",     "attributes",     "icon_xy",
                                "cursor_xy",      "use_name",        "minus",         "prompts",        "bag_map",
                                "candidate_map",  "status_map",      "status_left",   "skill_bank",     "skill_levels",
                                "status_icons",   "key_map",         "display_map",   "record_actions", "record_time",
                                "text_tile_base", "skill_tile_base", "skill_tile_end" });
    this->menu.palette = colorArray<64>(menu.at("palette"), "menu palette");
    this->menu.labels = glyphArray<72>(menu.at("labels"), "menu labels");
    this->menu.rootMap = cellArray<72>(menu.at("root_map"), "menu root map");
    this->menu.status = cellArray<21>(menu.at("status"), "menu status");
    this->menu.smallDigits = tileArray<10>(menu.at("small_digits"), "menu small digits");
    this->menu.actions = cellArray<36>(menu.at("actions"), "menu actions");
    this->menu.description = cellArray<56>(menu.at("description"), "menu description");
    this->menu.equipment = cellArray<120>(menu.at("equipment"), "menu equipment");
    this->menu.attributes = cellArray<110>(menu.at("attributes"), "menu attributes");
    this->menu.iconXy = coordinateArray<12>(menu.at("icon_xy"), "menu icon coordinates");
    this->menu.cursorXy = coordinateArray<12>(menu.at("cursor_xy"), "menu cursor coordinates");
    this->menu.useName = cellArray<16>(menu.at("use_name"), "menu use name");
    this->menu.minus = cellArray<2>(menu.at("minus"), "menu minus");
    this->menu.prompts = cellArray<100>(menu.at("prompts"), "menu prompts");
    this->menu.bagMap = cellArray<396>(menu.at("bag_map"), "menu bag map");
    this->menu.candidateMap = cellArray<112>(menu.at("candidate_map"), "menu candidate map");
    this->menu.statusMap = cellArray<204>(menu.at("status_map"), "menu status map");
    this->menu.statusLeft = cellArray<136>(menu.at("status_left"), "menu status left");
    this->menu.skillBank = cellArray<460>(menu.at("skill_bank"), "menu skill bank");
    this->menu.skillLevels = cellArray<74>(menu.at("skill_levels"), "menu skill levels");
    this->menu.statusIcons = cellArray<8>(menu.at("status_icons"), "menu status icons");
    this->menu.keyMap = cellArray<672>(menu.at("key_map"), "menu key map");
    this->menu.displayMap = cellArray<32>(menu.at("display_map"), "menu display map");
    this->menu.recordActions = cellArray<20>(menu.at("record_actions"), "menu record actions");
    this->menu.recordTime = cellArray<24>(menu.at("record_time"), "menu record time");
    this->menu.textTileBase = tileReference(menu.at("text_tile_base"), 16 * 16, "menu text tile base");
    this->menu.skillTileBase = tileReference(menu.at("skill_tile_base"), 16, "menu skill tile base");
    this->menu.skillTileEnd = tileReference(menu.at("skill_tile_end"), 0, "menu skill tile end");
    if(this->menu.skillTileEnd < this->menu.skillTileBase || (this->menu.skillTileEnd - this->menu.skillTileBase) % 16)
        throw std::runtime_error("Invalid menu skill tile range");

    const auto& shop = definitions->at("shop");
    json_checks::fields(shop, { "palette", "ui_tiles", "back_tiles", "back_map", "labels", "maps", "list_map",
                                "quantity_map", "digit_map", "currency", "icons", "compare", "list_name_tile_base",
                                "quantity_name_tile_base" });
    this->shop.palette = colorArray<64>(shop.at("palette"), "shop palette");
    this->shop.backMap = cellArray<960>(shop.at("back_map"), "shop back map");
    this->shop.labels = glyphArray<12>(shop.at("labels"), "shop labels");
    this->shop.maps = cellArray<80>(shop.at("maps"), "shop maps");
    this->shop.listMap = cellArray<96>(shop.at("list_map"), "shop list map");
    this->shop.quantityMap = cellArray<16>(shop.at("quantity_map"), "shop quantity map");
    this->shop.digitMap = cellArray<20>(shop.at("digit_map"), "shop digit map");
    this->shop.currency = cellArray<2>(shop.at("currency"), "shop currency");
    this->shop.icons = cellArray<48>(shop.at("icons"), "shop icons");
    this->shop.compare = cellArray<12>(shop.at("compare"), "shop compare");
    this->shop.listNameTileBase = tileReference(shop.at("list_name_tile_base"), 6 * 16, "shop list name tile base");
    this->shop.quantityNameTileBase =
        tileReference(shop.at("quantity_name_tile_base"), 16, "shop quantity name tile base");
    const auto loadBank = [&](const Json& bank, std::string& file) {
        json_checks::fields(bank, { "file", "bytes" });
        file = bank.at("file").get<std::string>();
        const auto expected = json_checks::bounded(bank.at("bytes"), 0xffffffff);
        const auto& raw = resources.bytes(file);
        if(raw.size() != expected) throw std::runtime_error("Invalid interface asset " + file);
        const auto atlas = TileAtlas::load(std::vector<uint8_t>(raw.begin(), raw.end()), file);
        checkPixelIndices(atlas.pixels, file);
        banks.emplace(file, atlas.pixels);
    };
    loadBank(shop.at("ui_tiles"), this->shop.uiTilesFile);
    loadBank(shop.at("back_tiles"), this->shop.backTilesFile);

    const auto& tactics = definitions->at("tactics");
    json_checks::fields(tactics, { "icons", "actions" });
    this->tactics.icons = cellArray<16>(tactics.at("icons"), "tactics icons");
    this->tactics.actions = cellArray<24>(tactics.at("actions"), "tactics actions");

    const auto& battle = definitions->at("battle");
    json_checks::fields(battle, { "enemy_window",        "command_window", "compact_window", "party_window",
                                  "list_window",         "divider",        "party_names",    "party_tiles",
                                  "enemy_names",         "enemy_tiles",    "command_fonts",  "command_xy",
                                  "number_offsets",      "level_offsets",  "meter_full",     "charge_full",
                                  "meter_empty",         "meter_offsets",  "list_map",       "list_digits",
                                  "window_tiles",        "number_tiles",   "meter_tiles",    "list_text_tile_base",
                                  "list_digit_tile_base" });
    this->battle.enemyWindow = cellArray<81>(battle.at("enemy_window"), "battle enemy window");
    this->battle.commandWindow = cellArray<81>(battle.at("command_window"), "battle command window");
    this->battle.compactWindow = cellArray<81>(battle.at("compact_window"), "battle compact window");
    this->battle.partyWindow = cellArray<198>(battle.at("party_window"), "battle party window");
    this->battle.listWindow = cellArray<198>(battle.at("list_window"), "battle list window");
    this->battle.divider = cellArray<9>(battle.at("divider"), "battle divider");
    this->battle.partyNames = glyphArray<16>(battle.at("party_names"), "battle party names");
    this->battle.partyTiles = tileArray<8>(battle.at("party_tiles"), "battle party tiles");
    const auto& enemyNames = battle.at("enemy_names");
    if(!enemyNames.is_object() || enemyNames.empty()) throw std::runtime_error("Invalid battle enemy names");
    for(const auto& row : enemyNames.items()) {
        const auto id = std::stoul(row.key());
        if(!id || id > UINT16_MAX || std::to_string(id) != row.key())
            throw std::runtime_error("Invalid battle enemy name ID");
        this->battle.enemyNames.emplace(unsigned(id), glyphArray<3>(row.value(), "battle enemy name"));
    }
    this->battle.enemyTiles = tileArray<12>(battle.at("enemy_tiles"), "battle enemy tiles");
    this->battle.commandFonts = glyphArray<30>(battle.at("command_fonts"), "battle command fonts");
    this->battle.commandXy = coordinateArray<12>(battle.at("command_xy"), "battle command coordinates");
    this->battle.numberOffsets = coordinateArray<16>(battle.at("number_offsets"), "battle number offsets");
    this->battle.levelOffsets = coordinateArray<8>(battle.at("level_offsets"), "battle level offsets");
    this->battle.meterFull = cellArray<6>(battle.at("meter_full"), "battle meter full");
    this->battle.chargeFull = cellArray<6>(battle.at("charge_full"), "battle charge full");
    this->battle.meterEmpty = cellArray<6>(battle.at("meter_empty"), "battle meter empty");
    this->battle.meterOffsets = coordinateArray<8>(battle.at("meter_offsets"), "battle meter offsets");
    this->battle.listMap = cellArray<168>(battle.at("list_map"), "battle list map");
    this->battle.windowTiles = tileArray<5>(battle.at("window_tiles"), "battle window tiles");
    this->battle.numberTiles = tileArray<3>(battle.at("number_tiles"), "battle number tiles");
    this->battle.meterTiles = tileArray<4>(battle.at("meter_tiles"), "battle meter tiles");
    for(const auto start : this->battle.partyTiles) checkTileSpan(start, 4, "battle party tiles");
    for(size_t command = 0; command < this->battle.commandFonts.size(); command += 5) {
        checkTileSpan(this->battle.commandFonts[command + 1], 4, "battle command tiles");
        checkTileSpan(this->battle.commandFonts[command + 3], 4, "battle command tiles");
    }
    for(const auto start : this->battle.numberTiles) checkTileSpan(start, 10, "battle number tiles");
    for(size_t i = 2; i < this->battle.meterTiles.size(); ++i)
        checkTileSpan(this->battle.meterTiles[i], 8, "battle partial meter tiles");
    for(size_t i = 0; i < this->battle.numberOffsets.size(); i += 2) {
        checkPanelOffset(this->battle.numberOffsets[i], 3, this->battle.partyWindow.size(), "battle number offset");
        checkPanelOffset(this->battle.numberOffsets[i + 1], 3, this->battle.compactWindow.size(),
                         "battle compact number offset");
    }
    for(size_t i = 0; i < this->battle.levelOffsets.size(); i += 2)
        checkPanelOffset(this->battle.levelOffsets[i], 2, this->battle.partyWindow.size(), "battle level offset");
    for(const auto offset : this->battle.meterOffsets)
        checkPanelOffset(offset, 6, this->battle.partyWindow.size(), "battle meter offset");
    this->battle.listTextTileBase =
        tileReference(battle.at("list_text_tile_base"), 6 * 16, "battle list text tile base");
    this->battle.listDigitTileBase =
        tileReference(battle.at("list_digit_tile_base"), 6 * 4, "battle list digit tile base");
    if(this->battle.listTextTileBase < this->battle.listDigitTileBase + 6 * 4 &&
       this->battle.listDigitTileBase < this->battle.listTextTileBase + 6 * 16)
        throw std::runtime_error("Overlapping battle list tile ranges");
    battleListDigits = decodeHexTiles(battle.at("list_digits").get_ref<const std::string&>(), 20 * tilePixelCount,
                                      "battle digit sheet");
    checkPixelIndices(battleListDigits, "battle digit sheet");

    const auto& treasure = definitions->at("treasure");
    json_checks::fields(treasure, { "popup", "selection", "party_names" });
    this->treasure.popup = cellArray<56>(treasure.at("popup"), "treasure popup");
    this->treasure.selection = cellArray<60>(treasure.at("selection"), "treasure selection");
    if(!treasure.at("party_names").is_array() || treasure.at("party_names").size() != 7)
        throw std::runtime_error("Invalid treasure party names");
    for(const auto& row : treasure.at("party_names"))
        this->treasure.partyNames.push_back(glyphArray<2>(row, "treasure party name"));

    keyNameGlyphs = glyphLists(definitions->at("key_names"), "key names", 10, 0);
    // Eleven authored money lines, then the ten skill labels.
    cashSkillNames = glyphLists(definitions->at("skill_names"), "cash skill names", 21, 0);
    prompts = glyphLists(definitions->at("prompts"), "prompts", 5, 0);

    std::map<std::string, CharacterInterface> presentationInterfaces;
    for(const auto& entry : characterResources->presentations().items()) {
        const auto decoded = decodeCharacterInterface(entry.value().at("ui"));
        presentationInterfaces.emplace(entry.key(), decoded);
    }
    for(const auto& character : characterResources->characters()) {
        json_checks::requiredFields(character, { "id", "world_actor_id", "presentation" });
        const auto id = unsigned(json_checks::positive(character.at("id"), UINT32_MAX));
        const auto worldActor = unsigned(json_checks::positive(character.at("world_actor_id"), UINT32_MAX));
        const auto found = presentationInterfaces.find(character.at("presentation").get<std::string>());
        if(found == presentationInterfaces.end()) throw std::runtime_error("Unknown character presentation");
        if(!characterInterfaces.emplace(id, found->second).second ||
           !worldActorInterfaces.emplace(worldActor, found->second).second)
            throw std::runtime_error("Duplicate character interface identity");
    }

    static const std::map<std::string, unsigned> icons{ { "sword", 1 }, { "bow", 2 },       { "blade", 3 },
                                                        { "spear", 4 }, { "shield", 5 },    { "helmet", 7 },
                                                        { "armor", 8 }, { "accessory", 9 }, { "medicine", 10 },
                                                        { "tool", 12 } };
    const auto& itemsDoc = resources.json("items.json");
    if(itemsDoc.at("schema") != 1) throw std::runtime_error("Invalid items resource schema");
    for(const auto& row : itemsDoc.at("items")) {
        const unsigned id = row.at("id").get<unsigned>();
        const auto name = glyphList(row.at("name_glyphs"), "item name", UINT16_MAX);
        const auto description = glyphList(row.at("description_glyphs"), "item description", UINT16_MAX);
        const auto iconIt = icons.find(row.at("type").get_ref<const std::string&>());
        const unsigned icon = iconIt == icons.end() ? 0u : iconIt->second;
        itemNames.emplace(id, name);
        itemDescriptions.emplace(id, description);
        itemIcons.emplace(id, icon);
        // Tiered equipment keeps the authored description and icon and only
        // gains the "+1".."+10" suffix on its name.
        if(!isUpgradeableType(row.at("type").get_ref<const std::string&>())) continue;
        if(id >= kEquipmentTierStride)
            throw std::runtime_error("Upgradeable equipment identity must stay below the tier stride");
        for(unsigned tier = 1; tier <= kMaxEquipmentTier; ++tier) {
            auto tieredName = name;
            appendTierSuffix(tieredName, tier);
            const auto tiered = upgradedEquipmentId(id, tier);
            itemNames.emplace(tiered, std::move(tieredName));
            itemDescriptions.emplace(tiered, description);
            itemIcons.emplace(tiered, icon);
        }
    }
    static const std::map<std::string, unsigned> skillCategoryIcons{
        { "field_heal", 0 }, { "support", 1 }, { "attack", 2 }, { "special", 2 }
    };
    const auto& skillsDoc = resources.json("skills.json");
    if(skillsDoc.at("schema") != 1) throw std::runtime_error("Invalid skills resource schema");
    for(const auto& row : skillsDoc.at("skills")) {
        const unsigned id = row.at("id").get<unsigned>();
        skillNames.emplace(id, glyphList(row.at("name_glyphs"), "skill name", UINT16_MAX));
        skillDescriptions.emplace(id, glyphList(row.at("description_glyphs"), "skill description", UINT16_MAX));
        skillCosts.emplace(id, row.at("mp_cost").get<unsigned>());
        const auto iconIt = skillCategoryIcons.find(row.at("category").get_ref<const std::string&>());
        skillIcons.emplace(id, iconIt == skillCategoryIcons.end() ? 2u : iconIt->second);
    }
}

const CharacterInterface& InterfaceAssets::characterInterface(unsigned id) const {
    const auto found = characterInterfaces.find(id);
    if(found == characterInterfaces.end()) throw std::runtime_error("Unknown character interface");
    return found->second;
}
const CharacterInterface& InterfaceAssets::worldActorInterface(unsigned id) const {
    const auto found = worldActorInterfaces.find(id);
    if(found == worldActorInterfaces.end()) throw std::runtime_error("Unknown character interface actor");
    return found->second;
}
const CharacterInterface* InterfaceAssets::findWorldActorInterface(unsigned id) const {
    const auto found = worldActorInterfaces.find(id);
    return found == worldActorInterfaces.end() ? nullptr : &found->second;
}
std::shared_ptr<const InterfaceAssets> Content::interfaceAssets() const {
    const std::lock_guard<std::mutex> lock(*interfaceMutex);
    if(!interfaceCache) interfaceCache = std::make_shared<const InterfaceAssets>(*this);
    return interfaceCache;
}
} // namespace tt
