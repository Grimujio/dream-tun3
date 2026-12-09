#include "tt/content/interface_assets.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <stdexcept>

namespace tt {
namespace {
template <size_t N> std::array<uint16_t, N> tileArray(const Json& value, const char* location) {
    if(!value.is_array() || value.size() != N) throw std::runtime_error(std::string("Invalid ") + location);
    std::array<uint16_t, N> result{};
    for(size_t i = 0; i < N; ++i) result[i] = uint16_t(json_checks::bounded(value.at(i), 65535));
    return result;
}
TileCell tileCell(const Json& value, const char* location) {
    if(!value.is_array() || value.size() != 5) throw std::runtime_error(std::string("Invalid ") + location);
    TileCell cell;
    if(!value.at(0).is_null()) cell.tile = uint16_t(json_checks::bounded(value.at(0), 65534));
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
        if(!value.at(i).is_number_integer()) throw std::runtime_error(std::string("Invalid ") + location);
        const auto number = value.at(i).get<int64_t>();
        if(number < -1048576 || number > 1048576) throw std::runtime_error(std::string("Invalid ") + location);
        result[i] = int(number);
    }
    return result;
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
// The battle menu digits are published as one hexadecimal string of 8x8 tiles; decode it once.
std::vector<uint8_t> decodeTiles(const std::string& hex, size_t minimum) {
    if(hex.size() % 2) throw std::runtime_error("Invalid battle digit sheet");
    std::vector<uint8_t> bytes;
    bytes.reserve(hex.size() / 2);
    for(size_t at = 0; at < hex.size(); at += 2) {
        const auto digit = [](char value) -> int {
            if(value >= '0' && value <= '9') return value - '0';
            if(value >= 'a' && value <= 'f') return value - 'a' + 10;
            if(value >= 'A' && value <= 'F') return value - 'A' + 10;
            return -1;
        };
        const int high = digit(hex[at]), low = digit(hex[at + 1]);
        if(high < 0 || low < 0) throw std::runtime_error("Invalid battle digit sheet");
        bytes.push_back(uint8_t(high * 16 + low));
    }
    if(bytes.size() < minimum || bytes.size() % 64) throw std::runtime_error("Invalid battle digit sheet");
    return bytes;
}
CharacterInterface decodeCharacterInterface(const Json& ui) {
    json_checks::fields(ui, { "format", "file", "name_glyphs", "glyph_tiles", "name_map", "battle_name_background",
                              "shop_spacing", "record_spacing" });
    if(ui.at("format") != "rgba8") throw std::runtime_error("Unsupported character interface format");
    CharacterInterface result;
    result.file = ui.at("file").get<std::string>();
    result.nameGlyphs = glyphArray<2>(ui.at("name_glyphs"), "character name glyphs");
    result.glyphTiles = tileArray<2>(ui.at("glyph_tiles"), "character glyph tiles");
    result.nameMap = cellArray<8>(ui.at("name_map"), "character name map");
    result.battleNameBackground = uint16_t(json_checks::bounded(ui.at("battle_name_background"), 63));
    result.shopSpacing = uint16_t(json_checks::bounded(ui.at("shop_spacing"), 255));
    result.recordSpacing = uint16_t(json_checks::bounded(ui.at("record_spacing"), 255));
    return result;
}
} // namespace

InterfaceAssets::InterfaceAssets(const Content& content) : characterResources(content.characterResources()) {
    const ResourceBundle resources(content);
    const auto definitions = resources.jsonDocument("original_interface.json");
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
    this->menu.textTileBase = uint16_t(json_checks::bounded(menu.at("text_tile_base"), 65535));
    this->menu.skillTileBase = uint16_t(json_checks::bounded(menu.at("skill_tile_base"), 65535));
    this->menu.skillTileEnd = uint16_t(json_checks::bounded(menu.at("skill_tile_end"), 65535));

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
    this->shop.listNameTileBase = uint16_t(json_checks::bounded(shop.at("list_name_tile_base"), 65535));
    this->shop.quantityNameTileBase = uint16_t(json_checks::bounded(shop.at("quantity_name_tile_base"), 65535));
    const auto loadBank = [&](const Json& bank, std::string& file) {
        json_checks::fields(bank, { "file", "bytes" });
        file = bank.at("file").get<std::string>();
        const auto expected = json_checks::bounded(bank.at("bytes"), 0xffffffff);
        const auto raw = resources.bytes(file);
        if(raw.size() != expected) throw std::runtime_error("Invalid interface asset " + file);
        const auto atlas = TileAtlas::load(std::vector<uint8_t>(raw.begin(), raw.end()), file);
        banks.emplace(file, atlas.pixels);
    };
    loadBank(shop.at("ui_tiles"), this->shop.uiTilesFile);
    loadBank(shop.at("back_tiles"), this->shop.backTilesFile);

    const auto& tactics = definitions->at("tactics");
    json_checks::fields(tactics, { "icons", "actions" });
    this->tactics.icons = cellArray<16>(tactics.at("icons"), "tactics icons");
    this->tactics.actions = cellArray<24>(tactics.at("actions"), "tactics actions");

    const auto& battle = definitions->at("battle");
    json_checks::fields(battle, { "enemy_window",
                                  "command_window",
                                  "compact_window",
                                  "party_window",
                                  "list_window",
                                  "divider",
                                  "party_names",
                                  "party_tiles",
                                  "enemy_names",
                                  "enemy_tiles",
                                  "command_fonts",
                                  "command_xy",
                                  "number_offsets",
                                  "level_offsets",
                                  "meter_full",
                                  "charge_full",
                                  "meter_empty",
                                  "meter_offsets",
                                  "list_map",
                                  "list_digits",
                                  "window_tiles",
                                  "number_tiles",
                                  "meter_tiles",
                                  "packed_number_tile_base",
                                  "list_text_tile_base",
                                  "list_digit_tile_base" });
    this->battle.enemyWindow = cellArray<81>(battle.at("enemy_window"), "battle enemy window");
    this->battle.commandWindow = cellArray<81>(battle.at("command_window"), "battle command window");
    this->battle.compactWindow = cellArray<81>(battle.at("compact_window"), "battle compact window");
    this->battle.partyWindow = cellArray<198>(battle.at("party_window"), "battle party window");
    this->battle.listWindow = cellArray<198>(battle.at("list_window"), "battle list window");
    this->battle.divider = cellArray<9>(battle.at("divider"), "battle divider");
    this->battle.partyNames = glyphArray<16>(battle.at("party_names"), "battle party names");
    this->battle.partyTiles = tileArray<8>(battle.at("party_tiles"), "battle party tiles");
    this->battle.enemyNames = glyphArray<429>(battle.at("enemy_names"), "battle enemy names");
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
    this->battle.packedNumberTileBase = uint16_t(json_checks::bounded(battle.at("packed_number_tile_base"), 65535));
    this->battle.listTextTileBase = uint16_t(json_checks::bounded(battle.at("list_text_tile_base"), 65535));
    this->battle.listDigitTileBase = uint16_t(json_checks::bounded(battle.at("list_digit_tile_base"), 65535));
    battleListDigits = decodeTiles(battle.at("list_digits").get_ref<const std::string&>(), 10 * 64);

    const auto& treasure = definitions->at("treasure");
    json_checks::fields(treasure, { "popup", "selection", "party_names" });
    this->treasure.popup = cellArray<56>(treasure.at("popup"), "treasure popup");
    this->treasure.selection = cellArray<60>(treasure.at("selection"), "treasure selection");
    if(!treasure.at("party_names").is_array() || treasure.at("party_names").size() != 7)
        throw std::runtime_error("Invalid treasure party names");
    for(const auto& row : treasure.at("party_names"))
        this->treasure.partyNames.push_back(glyphArray<2>(row, "treasure party name"));

    keyNameGlyphs = glyphLists(definitions->at("key_names"), "key names", 10, 0);
    cashSkillNames = glyphLists(definitions->at("skill_names"), "cash skill names", 20, 0);
    prompts = glyphLists(definitions->at("prompts"), "prompts", 5, 0);

    std::map<std::string, CharacterInterface> presentationInterfaces;
    for(const auto& entry : characterResources->presentations().items()) {
        const auto decoded = decodeCharacterInterface(entry.value().at("ui"));
        characterPresentations.push_back(decoded);
        presentationInterfaces.emplace(entry.key(), decoded);
    }
    for(const auto& character : characterResources->characters()) {
        json_checks::requiredFields(character, { "id", "world_actor_id", "presentation" });
        const auto id = unsigned(json_checks::bounded(character.at("id"), 65535));
        const auto worldActor = unsigned(json_checks::bounded(character.at("world_actor_id"), 65535));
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
    const auto itemsDoc = resources.json("items.json");
    if(itemsDoc.at("schema") != 1) throw std::runtime_error("Invalid items resource schema");
    for(const auto& row : itemsDoc.at("items")) {
        const unsigned id = row.at("id").get<unsigned>();
        itemNames.emplace(id, glyphList(row.at("name_glyphs"), "item name"));
        itemDescriptions.emplace(id, glyphList(row.at("description_glyphs"), "item description"));
        const auto iconIt = icons.find(row.at("type").get_ref<const std::string&>());
        itemIcons.emplace(id, iconIt == icons.end() ? 0u : iconIt->second);
    }
    static const std::map<std::string, unsigned> skillCategoryIcons{
        { "field_heal", 0 }, { "support", 1 }, { "attack", 2 }, { "special", 2 }
    };
    const auto skillsDoc = resources.json("skills.json");
    if(skillsDoc.at("schema") != 1) throw std::runtime_error("Invalid skills resource schema");
    for(const auto& row : skillsDoc.at("skills")) {
        const unsigned id = row.at("id").get<unsigned>();
        skillNames.emplace(id, glyphList(row.at("name_glyphs"), "skill name"));
        skillDescriptions.emplace(id, glyphList(row.at("description_glyphs"), "skill description"));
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
    std::call_once(*interfaceOnce, [&] { interfaceCache = std::make_shared<const InterfaceAssets>(*this); });
    return interfaceCache;
}
} // namespace tt
