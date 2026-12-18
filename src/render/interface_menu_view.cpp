#include "tt/render/interface_view.hpp"
#include "interface_plane.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
constexpr unsigned menuTextPageFrames = 120;
constexpr int traitNameLeft(size_t index) { return 192 + int(index) * 48; }
constexpr int traitNameRight(size_t index, size_t count) { return index == 0 && count > 1 ? 240 : 272; }

void drawTraitDescription(const Content& content, std::vector<uint32_t>& pixels, const std::string& text,
                          unsigned frame, uint32_t ink) {
    constexpr int left = 40, top = 82, right = 280, lineHeight = 16;
    constexpr size_t visibleLines = (224 - top) / lineHeight;
    std::vector<std::vector<uint32_t>> lines(1);
    int lineWidth = 0;
    for(auto id : utf8Glyphs(text)) {
        const auto width = glyphWidth(id, true);
        if(id == '\n' || lineWidth + width > right - left) {
            lines.emplace_back();
            lineWidth = 0;
            if(id == '\n') continue;
        }
        lines.back().push_back(id);
        lineWidth += width;
    }
    const auto pages = (lines.size() + visibleLines - 1) / visibleLines;
    const auto first = (frame / menuTextPageFrames % pages) * visibleLines;
    for(size_t line = first; line < std::min(lines.size(), first + visibleLines); ++line)
        panelText(content, pixels, lines[line], left, top + int(line - first) * lineHeight, ink, right);
}
} // namespace

InterfaceView::InterfaceView(const Content& content)
    : content(content), assets(content.interfaceAssets()), menuTiles(buildTiles(false)), shopTiles(buildTiles(true)) {}
std::vector<uint8_t> InterfaceView::buildTiles(bool shopMode) const {
    std::vector<uint8_t> tiles{};
    const auto& banks = this->assets->banks;
    auto load = [&](const std::string& file, unsigned tile) {
        const auto& bytes = banks.at(file);
        if(bytes.size() % tilePixelCount || tile + bytes.size() / tilePixelCount > emptyTile)
            throw std::runtime_error("Interface bank exceeds tile atlas");
        tiles.resize(std::max(tiles.size(), size_t(tile) * tilePixelCount + bytes.size()));
        std::copy(bytes.begin(), bytes.end(), tiles.begin() + tile * tilePixelCount);
    };
    load(assets->shop.uiTilesFile, 0x140);
    load(assets->shop.backTilesFile, 0x500);
    const GlyphListView labels = shopMode ? GlyphListView(assets->shop.labels) : GlyphListView(assets->menu.labels);
    for(unsigned i = 0; i < labels.size && labels[i]; ++i) rasterGlyph(tiles, content, labels[i], 4 + i * 4);
    return tiles;
}
const CharacterInterface& InterfaceView::uiForWorld(unsigned actor) const { return assets->worldActorInterface(actor); }
const CharacterInterface& InterfaceView::uiForCharacter(unsigned id) const { return assets->characterInterface(id); }
const SpriteBank* InterfaceView::imagesForWorld(unsigned actor) const {
    const auto* ui = assets->findWorldActorInterface(actor);
    if(!ui) return nullptr;
    auto found = characterImages.find(ui->file);
    if(found == characterImages.end())
        found = characterImages.emplace(ui->file, SpriteBank(*assets->characterResources, ui->file)).first;
    return &found->second;
}
unsigned InterfaceView::imageSpacing(const std::vector<unsigned>& actors, bool record) const {
    unsigned spacing = 32;
    for(unsigned actor : actors) {
        if(!imagesForWorld(actor)) continue;
        const auto& ui = uiForWorld(actor);
        spacing = std::min(spacing, unsigned(record ? ui.recordSpacing : ui.shopSpacing));
    }
    return spacing;
}
std::vector<uint32_t> InterfaceView::menu(const MenuPresentation& presentation) const {
    const auto& menu = presentation.state;
    Plane v(content, *this->assets, false, menuTiles);
    v.textFrame = presentation.frame;
    const auto& a = assets->menu;
    const auto& s = assets->shop;
    struct Portrait {
        const SpriteBank* images;
        int x, y;
        const char* frame;
    };
    std::vector<Portrait> portraits;
    auto portrait = [&](unsigned id, int x, int y, const char* frame = "menu") {
        if(const auto* images = imagesForWorld(id)) portraits.push_back({ images, x * 8, y * 8, frame });
    };
    auto finish = [&] {
        auto out = v.render();
        for(const auto& p : portraits) characterSprite(out, *p.images, p.frame, p.x, p.y);
        return out;
    };
    auto summary = [&](size_t seat, int x, int y) {
        const auto& character = presentation.actors[seat];
        if(!character.present) return;
        const auto& c = character;
        v.characterName(uiForWorld(character.sprite), x, y);
        v.map(a.status, 7, 3, x, y + 2);
        const unsigned dim = !c.hp;
        // Both sides of the separator use the same four-tile capacity. A packed
        // value starts right after its label instead of hugging the separator.
        auto value = [&](uint64_t number, int row) {
            if(std::to_string(number).size() > 4)
                v.smallLeft(number, 4, x + 2, row, dim);
            else
                v.small(number, 4, x + 5, row, dim);
        };
        value(c.level, y + 2);
        value(c.hp, y + 3);
        v.small(c.maxHp, 4, x + 10, y + 3, dim);
        value(c.mp, y + 4);
        v.small(c.maxMp, 4, x + 10, y + 4, dim);
    };
    auto root = [&] {
        v.frame(2, 1, 5, 19);
        v.frame(2, 22, 9, 3);
        v.frame(12, 1, 18, 24);
        v.map(a.rootMap, 4, 18, 3, 2);
        v.clear(3, 10, 4, 2);
        const auto barracksLabel = utf8Glyphs("军营");
        const auto barracksTile = v.allocateTiles(unsigned(barracksLabel.size()) * 4);
        TileCells<8> barracksCells{};
        for(unsigned i = 0; i < barracksLabel.size() && i < 2; ++i) {
            const auto tile = barracksTile + i * 4;
            v.glyph(barracksLabel[i], tile);
            for(unsigned part = 0; part < 4; ++part)
                barracksCells[(part / 2) * 4 + i * 2 + part % 2] = TileCell{ uint16_t(tile + part) };
        }
        v.map(barracksCells, 4, 2, 3, 10);
        v.number(presentation.gold, 7, 9, 23);
        v.map(s.currency, 1, 2, 10, 23);
        for(unsigned i = 0; i < 4; ++i) {
            if(!presentation.actors[i].present) continue;
            int y = 2 + i * 6;
            portrait(presentation.actors[i].sprite, presentation.actors[i].rear ? 15 : 13, y);
            summary(i, 19, y);
        }
    };
    int arrowX = 8, arrowY = 16 + int(menu.row) * 16;
    bool showArrow = true;
    std::string equipmentHpLabel;
    const auto actorSeat = std::min<size_t>(menu.actor, presentation.actors.size() - 1);
    const unsigned actor = presentation.actors[actorSeat].sprite;
    const MenuActor* c = presentation.actors[actorSeat].present ? &presentation.actors[actorSeat] : nullptr;
    if((menu.page == MenuPage::Items || menu.page == MenuPage::Tactics) && menu.stage == MenuStage::Recipient) {
        root();
        v.clear(2, 1, 10, 25);
        v.frame(2, 1, 9, 3);
        v.frame(2, 5, 3, 3);
        unsigned quantity = 0;
        if(menu.page == MenuPage::Items) {
            const auto& entry = presentation.selectedEntry;
            v.name(entry.item, 0x358);
            quantity = entry.quantity;
        } else if(c) {
            unsigned id = c->tactics[menu.row];
            if(const auto it = this->assets->skillNames.find(id); it != this->assets->skillNames.end()) {
                v.text(it->second, 0x358);
                quantity = this->assets->skillCosts.at(id);
            }
        }
        v.map(a.useName, 8, 2, 3, 2);
        v.number(quantity, 2, 4, 6, 0, true);
        auto out = finish();
        const bool group =
            menu.page == MenuPage::Items ? presentation.selectedItemGroup : presentation.selectedTacticGroup;
        if(group) {
            for(unsigned i = 0; i < 4; ++i)
                if(presentation.actors[i].present) v.cursor(out, 136, 16 + i * 48, presentation.frame);
        } else
            v.cursor(out, 136, 16 + menu.recipient * 48, presentation.frame);
        return out;
    }
    if(menu.page == MenuPage::Root || menu.page == MenuPage::Formation || menu.choosingActor) {
        root();
        if(menu.page == MenuPage::Formation || menu.choosingActor) {
            arrowX = 136;
            arrowY = 16 + int(menu.choosingActor ? menu.actor : menu.row) * 48;
        }
    } else if(menu.page == MenuPage::Status && c) {
        v.frame(2, 1, 5, 3);
        v.frame(13, 1, 17, 24);
        v.frame(2, 7, 9, 18);
        v.map(a.rootMap, 4, 2, 3, 2, 24);
        portrait(actor, 14, 2);
        summary(actorSeat, 19, 2);
        v.map(a.statusMap, 12, 17, 14, 8);
        v.map(a.statusLeft, 8, 17, 3, 8);
        v.clear(14, 8, 16, 14);
        const auto gear = c->equipmentStats;
        const uint64_t base[] = { c->strength, c->defense, c->magicDefense, c->intelligence, c->speed };
        const int64_t contributions[] = { gear.attack, gear.defense, gear.magicDefense, gear.intelligence, gear.speed };
        for(unsigned i = 0; i < 5; ++i) {
            v.number(base[i], 3, 23, 8 + i * 2);
            const auto amount = uint64_t(std::abs(contributions[i]));
            v.number(amount, 3, 29, 8 + i * 2, contributions[i] < 0 ? 1 : 0);
            if(contributions[i] < 0) v.map(a.minus, 1, 2, amount < 100 ? 27 : 26, 8 + i * 2);
        }
        v.number(c->remainingXp, 5, 29, 23);
        // "必杀技" is the second skill label, right after the authored money lines.
        v.text(assets->cashSkillNames.at(12), a.textTileBase);
        constexpr unsigned skillRowTiles = 16;
        const size_t slots = (a.skillTileEnd - a.skillTileBase) / skillRowTiles;
        if(slots && !c->specialSkills.empty()) {
            constexpr size_t glyphsPerRow = skillRowTiles / 4;
            size_t namePages = 1;
            for(const auto skill : c->specialSkills) {
                const auto size = assets->skillNames.at(skill).size();
                namePages = std::max(namePages, (size + glyphsPerRow - 1) / glyphsPerRow);
            }
            const auto pageFrames = namePages * menuTextPageFrames;
            const auto pages = (c->specialSkills.size() + slots - 1) / slots;
            const auto first = (presentation.frame / pageFrames % pages) * slots;
            v.textFrame = unsigned(presentation.frame % pageFrames);
            for(size_t row = 0; row < slots && first + row < c->specialSkills.size(); ++row)
                v.text(assets->skillNames.at(c->specialSkills[first + row]),
                       a.skillTileBase + unsigned(row) * skillRowTiles);
            v.textFrame = presentation.frame;
        }
        if(menu.stage != MenuStage::Overview && !c->traits.empty()) {
            v.clear(0, 7, 32, 20);
            v.frame(0, 7, 31, 19);
            showArrow = false;
        } else if(!c->traits.empty()) {
            const unsigned selectedTrait = menu.row % unsigned(c->traits.size());
            arrowX = 144 + int(selectedTrait) * 48;
            const auto name = utf8Glyphs(c->traits[selectedTrait].name);
            if(textPage(name, traitNameRight(selectedTrait, c->traits.size()) - traitNameLeft(selectedTrait),
                        presentation.frame, true)
                   .multiple)
                arrowX -= 2;
            arrowY = 160;
            showArrow = true;
        } else {
            showArrow = false;
        }
    } else if(menu.page == MenuPage::Items) {
        v.frame(1, 1, 5, 3);
        v.frame(7, 1, 23, 3);
        v.frame(1, 5, 29, 3);
        v.frame(1, 9, 29, 17);
        v.map(a.rootMap, 4, 2, 2, 2);
        v.map(a.actions, 18, 2, 10, 2);
        v.map(a.bagMap, 22, 16, 4, 10);
        const bool showFilterBar = menu.stage == MenuStage::Overview || menu.stage == MenuStage::Filter;
        if(!showFilterBar && menu.itemFilter != ItemFilter::Key) v.map(a.description, 28, 2, 2, 6);
        unsigned first = menu.first;
        if(menu.itemFilter == ItemFilter::Key) {
            std::vector<KeyItemView> visibleKeys;
            for(const auto& item : presentation.keyItems)
                if(!item.empty() && item.id < 10) visibleKeys.push_back(item);
            for(unsigned i = 0; i < 16 && first + i < visibleKeys.size(); ++i) {
                const auto& item = visibleKeys[first + i];
                v.text(assets->keyNameGlyphs.at(item.id), a.textTileBase + i * 16);
                v.map(s.icons, 2, 2, 2 + (i & 1) * 14, 10 + (i / 2) * 2, 11 * 4);
            }
            if(menu.stage == MenuStage::Overview) {
                arrowX = 64 + int(menu.action) * 56;
                arrowY = 16;
            } else if(menu.stage == MenuStage::Filter) {
                arrowX = 6 + int(menu.itemFilter) * 44;
                arrowY = 48;
            } else if(!visibleKeys.empty()) {
                const unsigned index = std::min(menu.row, unsigned(visibleKeys.size() - 1));
                arrowX = int(index & 1) * 112;
                arrowY = 80 + int((index - first) / 2) * 16;
            } else {
                showArrow = false;
            }
        } else {
            const auto& entries = presentation.bagEntries;
            for(unsigned i = 0; i < 16 && first + i < entries.size(); ++i) {
                const auto& entry = entries[first + i];
                v.item(entry.item, entry.quantity, a.textTileBase + i * 16, 2 + (i & 1) * 14, 10 + (i / 2) * 2, true);
            }
            if(menu.stage == MenuStage::Overview) {
                arrowX = 64 + int(menu.action) * 56;
                arrowY = 16;
            } else if(menu.stage == MenuStage::Filter) {
                arrowX = 6 + int(menu.itemFilter) * 44;
                arrowY = 48;
            } else if(!entries.empty()) {
                const unsigned index = std::min(menu.row, unsigned(entries.size() - 1));
                arrowX = int(index & 1) * 112;
                arrowY = 80 + int((index - first) / 2) * 16;
                const unsigned id = entries.at(index).item;
                if(menu.stage == MenuStage::Confirm)
                    v.text(assets->prompts.at(0), 0x320, 14);
                else if(const auto it = this->assets->itemDescriptions.find(id);
                        it != this->assets->itemDescriptions.end())
                    v.text(it->second, 0x320, 14);
            } else {
                showArrow = false;
            }
        }
    } else if(menu.page == MenuPage::Equipment && c) {
        v.frame(1, 1, 29, 7);
        v.frame(1, 9, 29, 3);
        v.frame(1, 13, 29, 13);
        for(unsigned r = 0; r < 6; ++r) {
            for(unsigned col = 0; col < 8; ++col) {
                v.front[(2 + r) * 32 + 4 + col] = a.equipment[r * 20 + col];
                v.front[(2 + r) * 32 + 18 + col] = a.equipment[r * 20 + 12 + col];
            }
        }
        v.map(a.description, 28, 2, 2, 10);
        for(unsigned i = 0; i < 6; ++i) {
            unsigned id = c->equipmentItems[i];
            const auto iconIt = this->assets->itemIcons.find(id);
            unsigned type = iconIt != this->assets->itemIcons.end() ? iconIt->second : 0;
            v.name(id, 0x358 + i * 16);
            const int iconX = a.iconXy[i * 2] + ((i & 1) ? 2 : 0);
            const int iconY = a.iconXy[i * 2 + 1];
            if(id && type && type <= 12) v.map(s.icons, 2, 2, iconX, iconY, (type - 1) * 4);
            if(v.isUpgradeableEquipment(id)) v.levelBadge(equipmentTier(id), iconX + 10, iconY + 1);
        }
        arrowX = a.cursorXy[menu.field * 2] + ((menu.field & 1) ? 16 : 0);
        arrowY = a.cursorXy[menu.field * 2 + 1];
        unsigned id = c->equipmentItems[menu.field];
        if((menu.stage != MenuStage::Overview)) {
            const auto& rows = c->equipmentOptions;
            v.map(a.candidateMap, 8, 12, 4, 14);
            for(unsigned i = 0; i < 6 && menu.first + i < rows.size(); ++i)
                if(rows[menu.first + i]) {
                    const unsigned optId = rows[menu.first + i]->item;
                    const unsigned optQty = rows[menu.first + i]->quantity;
                    const int rowY = 14 + int(i) * 2;
                    v.name(optId, a.textTileBase + i * 16);
                    const auto iconIt = this->assets->itemIcons.find(optId);
                    const unsigned type = iconIt != this->assets->itemIcons.end() ? iconIt->second : 0;
                    if(optId && type && type <= 12) v.map(s.icons, 2, 2, 2, rowY, (type - 1) * 4);
                    if(v.isUpgradeableEquipment(optId)) v.miniLevelBadge(equipmentTier(optId), 12, rowY + 1);
                    if(optQty) v.number(optQty, 2, 15, rowY, 0, true);
                }
            if(menu.row < rows.size()) {
                const auto entry = rows[menu.row];
                id = entry ? entry->item : 0;
            }
            arrowX = 0;
            arrowY = 112 + int(menu.row - menu.first) * 16;
        }
        const auto& gear = c->equipmentStats;
        const bool previewing = menu.stage != MenuStage::Overview && menu.row < c->equipmentOptions.size();
        const auto shown = (previewing && c->equipmentPreview) ? *c->equipmentPreview : gear;
        const int64_t currentValues[8] = {
            gear.attack, gear.defense,          gear.magicDefense,          gear.intelligence,
            gear.speed,  int64_t(gear.hitRate), int64_t(gear.criticalRate), int64_t(gear.maxHp),
        };
        const int64_t shownValues[8] = {
            shown.attack, shown.defense,          shown.magicDefense,          shown.intelligence,
            shown.speed,  int64_t(shown.hitRate), int64_t(shown.criticalRate), int64_t(shown.maxHp),
        };
        for(unsigned idx = 0; idx < 8; ++idx) {
            const int col = int(idx / 4);
            const int row = int(idx % 4);
            const int right = col == 0 ? 22 : 29;
            const int tileY = 14 + row * 3;
            const int64_t value = shownValues[idx];
            const uint64_t amount = value < 0 ? uint64_t(-(value + 1)) + 1 : uint64_t(value);
            const unsigned bank = previewing ? (value < currentValues[idx]   ? 1u
                                                : value > currentValues[idx] ? 2u
                                                                             : 0u)
                                             : (value < 0 ? 1u : 0u);
            v.number(amount, 2, right, tileY, bank);
            if(value < 0) v.map(a.minus, 1, 2, amount < 10 ? right - 1 : right - 2, tileY);
        }
        const auto selectedMaxHp = menu.field < c->equipmentMaxHp.size() ? c->equipmentMaxHp[menu.field] : 0;
        if(selectedMaxHp)
            equipmentHpLabel = "MAX HP +" + std::to_string(selectedMaxHp);
        else if(const auto it = this->assets->itemDescriptions.find(id); it != this->assets->itemDescriptions.end())
            v.text(it->second, 0x320, 14);
    } else if(menu.page == MenuPage::Tactics && c) {
        v.frame(1, 1, 5, 7);
        v.frame(7, 1, 23, 7);
        v.frame(1, 9, 29, 3);
        v.frame(1, 13, 29, 13);
        v.map(assets->tactics.actions, 4, 6, 2, 2);
        portrait(actor, 9, 3);
        summary(actorSeat, 15, 3);
        v.map(a.description, 28, 2, 2, 10);
        v.map(a.bagMap, 22, 12, 5, 14);
        const auto& skills = c->tactics;
        unsigned first = menu.first;
        for(unsigned i = 0; i < 12 && i + first < skills.size(); ++i) {
            unsigned id = skills[i + first];
            const auto nameIt = this->assets->skillNames.find(id);
            unsigned kind = 0, cost = 0;
            if(nameIt != this->assets->skillNames.end()) {
                kind = this->assets->skillIcons.at(id);
                cost = this->assets->skillCosts.at(id);
                v.text(nameIt->second, a.textTileBase + i * 16, 4, !kind && cost <= c->mp ? 2 : 3);
                v.map(assets->tactics.icons, 2, 2, 3 + (i & 1) * 14, 14 + (i / 2) * 2, kind * 4);
                v.number(cost, 2, 14 + (i & 1) * 14, 14 + (i / 2) * 2, kind || cost > c->mp ? 1 : 0, true);
            }
        }
        if(menu.stage == MenuStage::Overview) {
            arrowX = 0;
            arrowY = 16 + int(menu.action) * 16;
        } else {
            arrowX = 8 + int(menu.row & 1) * 112;
            arrowY = 112 + int((menu.row - first) / 2) * 16;
            if(menu.stage == MenuStage::Confirm || menu.prompt)
                v.text(assets->prompts.at(menu.stage == MenuStage::Confirm ? 0 : menu.prompt), 0x320, 14);
            else if(menu.row < skills.size()) {
                if(const auto it = this->assets->skillDescriptions.find(skills[menu.row]);
                   it != this->assets->skillDescriptions.end())
                    v.text(it->second, 0x320, 14);
            }
        }
        if(menu.action == 1 && (menu.stage != MenuStage::Overview)) {
            v.clear(8, 2, 6, 6);
            v.frame(7, 1, 7, 7);
            unsigned row = 0;
            for(unsigned i = 0; i < 4; ++i) {
                if(presentation.actors[i].present && i != actorSeat) {
                    v.characterName(uiForWorld(presentation.actors[i].sprite), 8, 2 + row * 2);
                    ++row;
                }
            }
            if(menu.stage == MenuStage::Transfer) {
                arrowX = 48;
                arrowY = 16 + int(menu.recipient) * 16;
            }
        }
    } else if(menu.page == MenuPage::Reserve) {
        v.frame(0, 1, 18, 24);
        v.frame(19, 1, 12, 24);
        for(unsigned i = 0; i < PartyRoster::activeCapacity && i < presentation.actors.size(); ++i) {
            const auto& member = presentation.actors[i];
            if(!member.present) continue;
            const int y = 2 + int(i) * 6;
            portrait(member.sprite, member.rear ? 3 : 1, y);
            summary(i, 7, y);
        }
        for(unsigned i = 0;
            i < PartyRoster::activeCapacity && PartyRoster::activeCapacity + i < presentation.actors.size(); ++i) {
            const auto& member = presentation.actors[PartyRoster::activeCapacity + i];
            if(!member.present) continue;
            const int y = 2 + int(i) * 6;
            portrait(member.sprite, 20, y);
            v.characterName(uiForWorld(member.sprite), 26, y);
            for(unsigned row = 0; row < 3; ++row) v.map(a.status, 5, 1, 26, y + 2 + int(row), row * 7);
            v.small(member.level, 3, 30, y + 2);
            v.small(member.maxHp, 3, 30, y + 3);
            v.small(member.maxMp, 3, 30, y + 4);
        }
        if(menu.stage == MenuStage::Confirm) {
            v.clear(10, 10, 13, 6);
            v.frame(10, 10, 12, 5);
            arrowX = 84;
            arrowY = (11 + int(menu.action) * 2) * 8;
        } else {
            const unsigned clamped = std::min(menu.row, unsigned(PartyRoster::partyCapacity - 1));
            const bool rightCol = clamped >= PartyRoster::activeCapacity;
            const unsigned row = clamped % PartyRoster::activeCapacity;
            arrowX = rightCol ? 192 : 40;
            arrowY = 16 + int(row) * 48;
        }
        if(!menu.notice.empty()) {
            v.clear(6, 22, 20, 4);
            v.frame(6, 22, 19, 3);
        }
    } else if(menu.page == MenuPage::Barracks) {
        const unsigned slotCount = unsigned(presentation.barracksActors.size());
        const unsigned page = menu.row / unsigned(PartyRoster::partyCapacity);
        const unsigned pageStart = page * unsigned(PartyRoster::partyCapacity);
        v.frame(0, 1, 15, 24);
        v.frame(16, 1, 15, 24);
        for(unsigned local = 0; local < PartyRoster::partyCapacity && pageStart + local < slotCount; ++local) {
            const auto& member = presentation.barracksActors[pageStart + local];
            if(!member.present) continue;
            const bool rightCol = local >= PartyRoster::activeCapacity;
            const unsigned row = local % PartyRoster::activeCapacity;
            const int colX = rightCol ? 16 : 0;
            const int y = 2 + int(row) * 6;
            portrait(member.sprite, colX + 1, y);
            v.characterName(uiForWorld(member.sprite), colX + 7, y);
            for(unsigned r = 0; r < 3; ++r) v.map(a.status, 5, 1, colX + 7, y + 2 + int(r), r * 7);
            v.small(member.level, 3, colX + 13, y + 2);
            v.small(member.maxHp, 3, colX + 13, y + 3);
            v.small(member.maxMp, 3, colX + 13, y + 4);
        }
        if(menu.stage == MenuStage::Confirm) {
            v.clear(10, 10, 13, 6);
            v.frame(10, 10, 12, 5);
            arrowX = 84;
            arrowY = (11 + int(menu.action) * 2) * 8;
        } else if(slotCount) {
            const unsigned clamped = std::min(menu.row, slotCount - 1) % unsigned(PartyRoster::partyCapacity);
            const bool rightCol = clamped >= PartyRoster::activeCapacity;
            const unsigned row = clamped % PartyRoster::activeCapacity;
            arrowX = rightCol ? 168 : 40;
            arrowY = 16 + int(row) * 48;
        } else {
            showArrow = false;
        }
        if(!menu.notice.empty()) {
            v.clear(6, 22, 20, 4);
            v.frame(6, 22, 19, 3);
        }
    } else if(menu.page == MenuPage::Display) {
        root();
        v.frame(2, 20, 9, 5);
        v.map(a.displayMap, 8, 4, 3, 21);
        arrowX = 8;
        arrowY = 168 + int(menu.row) * 16;
    } else if(isRecordPage(menu.page)) {
        const bool loadOnly = menu.page == MenuPage::LoadRecords;

        v.frame(1, 0, loadOnly ? 5 : 11, 3);

        if(loadOnly) {
            std::vector<TileCell> label;
            for(unsigned row = 0; row < 2; ++row)
                for(unsigned col = 6; col < 10; ++col) label.push_back(a.recordActions[row * 10 + col]);
            v.map(label, 4, 2, 2, 1);
        }

        else
            v.map(a.recordActions, 10, 2, 2, 1);

        for(unsigned slot = 0; slot < 3; ++slot) {
            unsigned y = 5 + slot * 8;
            v.frame(1, y - 1, 29, 7);
            v.map(a.recordTime, 12, 2, 6, y);

            const auto& record = menu.recordPreviews[slot];
            unsigned seconds = record.frames / 60;
            v.number(seconds / 3600, 3, 5, y);
            v.number((seconds / 60) % 60, 2, 10, y);
            v.number(seconds % 60, 2, 15, y);
        }

        const bool selecting = loadOnly || menu.stage != MenuStage::Overview;

        arrowX = selecting ? 0 : int(menu.action) * 48;
        arrowY = selecting ? 40 + int(menu.row) * 64 : 8;
    }

    auto out = finish();
    if(!equipmentHpLabel.empty()) {
        std::vector<uint32_t> glyphs;
        for(const unsigned char character : equipmentHpLabel) glyphs.push_back(character);
        panelText(content, out, GlyphListView(glyphs), 48, 80, v.palette[2]);
    }
    if(menu.page == MenuPage::Items) {
        if(menu.stage == MenuStage::Overview || menu.stage == MenuStage::Filter) {
            static constexpr const char* filterLabels[5] = { "全部", "消耗", "武器", "防具", "道具" };
            for(unsigned i = 0; i < 5; ++i) {
                const int x = int(Viewport::left) + 22 + int(i) * 44;
                panelUtf8Line(content, out, filterLabels[i], x, 48, x + 36, v.palette[2]);
            }
        } else if(menu.stage == MenuStage::List && menu.itemFilter == ItemFilter::Key) {
            panelUtf8Line(content, out, "剧情关键道具", int(Viewport::left) + 24, 48, int(Viewport::left) + 224,
                          v.palette[2]);
        }
    }
    if(menu.page == MenuPage::Equipment && c) {
        static constexpr const char* equipLabels[8] = {
            "攻击", "防御", "仙防", "智力", "速度", "命中", "会心", "生命",
        };
        for(unsigned idx = 0; idx < 8; ++idx) {
            const int col = int(idx / 4);
            const int row = int(idx % 4);
            const int labelX = col == 0 ? 168 : 224;
            const int y = (14 + row * 3) * 8;
            panelUtf8Line(content, out, equipLabels[idx], labelX, y, labelX + 32, v.palette[2]);
        }
    }
    if(isRecordPage(menu.page))
        for(unsigned slot = 0; slot < 3; ++slot) {
            const auto& record = menu.recordPreviews[slot];
            if(!record.valid) continue;
            const std::string label = "第" + std::to_string(record.playthrough) + "周目";
            panelUtf8Line(content, out, label, 208, (5 + slot * 8) * 8, 272, v.palette[2]);
        }
    if(menu.page == MenuPage::Status && c) {
        if(menu.stage == MenuStage::Overview) {
            static constexpr const char* statusLabels[5] = { "攻击", "防御", "仙防", "智力", "速度" };
            const auto& gear = c->equipmentStats;
            const int64_t contributions[] = { gear.attack, gear.defense, gear.magicDefense, gear.intelligence,
                                              gear.speed };
            for(unsigned i = 0; i < 5; ++i) {
                const int y = 64 + int(i) * 16;
                panelUtf8Line(content, out, statusLabels[i], 144, y, 180, v.palette[2]);
                if(contributions[i] >= 0) panelUtf8Line(content, out, "+", 228, y, 240, v.palette[2]);
            }
            panelUtf8Line(content, out, "特性", 144, 160, 176, v.palette[2]);
            for(size_t i = 0; i < std::min<size_t>(2, c->traits.size()); ++i) {
                const auto& trait = c->traits[i];
                panelText(content, out, utf8Glyphs(trait.name), traitNameLeft(i), 160,
                          trait.unlocked ? v.palette[2] : v.palette[3], traitNameRight(i, c->traits.size()),
                          presentation.frame);
            }
        } else if(!c->traits.empty()) {
            const auto& trait = c->traits[menu.row % c->traits.size()];
            const std::string status = trait.unlocked ? " 已解锁" : (" " + std::to_string(trait.minLevel) + "级解锁");
            auto nameGlyphs = utf8Glyphs(trait.name);
            const auto statusGlyphs = utf8Glyphs(status);
            int statusWidth = 0;
            for(auto id : statusGlyphs) statusWidth += glyphWidth(id, true);
            if(statusWidth <= 240 && nameGlyphs.size() <= size_t((240 - statusWidth) / 16)) {
                const int statusLeft = 40 + int(nameGlyphs.size()) * 16;
                panelText(content, out, nameGlyphs, 40, 64, v.palette[2]);
                panelText(content, out, statusGlyphs, statusLeft, 64, trait.unlocked ? v.palette[2] : v.palette[3]);
            } else {
                const auto nameLength = nameGlyphs.size();
                nameGlyphs.push_back('\n');
                nameGlyphs.insert(nameGlyphs.end(), statusGlyphs.begin(), statusGlyphs.end());
                const auto page = textPage(nameGlyphs, 240, presentation.frame, true);
                const auto statusPage = page.first > nameLength;
                panelText(content, out, nameGlyphs, 40, 64, statusPage && !trait.unlocked ? v.palette[3] : v.palette[2],
                          280, presentation.frame);
            }
            drawTraitDescription(content, out, trait.description, presentation.frame, v.palette[2]);
        }
    }

    if(isRecordPage(menu.page))
        for(unsigned slot = 0; slot < 3; ++slot) {
            const auto& record = menu.recordPreviews[slot];

            const auto& recordActors = presentation.recordActors[slot];
            std::vector<unsigned> actorIds(recordActors.begin(), recordActors.end());
            const unsigned spacing = imageSpacing(actorIds, true);

            if(!record.valid) continue;

            for(unsigned i = 0; i < 8; ++i) {
                const unsigned actor = recordActors[i];

                if(const auto* images = imagesForWorld(actor))
                    characterSprite(out, *images, "record", 16 + i * spacing, (7 + slot * 8) * 8);
            }
        }

    if(menu.choosingActor) v.cursor(out, 8, 16 + menu.rootRow * 16, presentation.frame, false);
    if(menu.page == MenuPage::Items && (menu.stage != MenuStage::Overview))
        v.cursor(out, 64 + menu.action * 56, 16, presentation.frame, false);
    if(menu.page == MenuPage::Equipment && (menu.stage != MenuStage::Overview))
        v.cursor(out, a.cursorXy[menu.field * 2], a.cursorXy[menu.field * 2 + 1], presentation.frame, false);
    if(menu.page == MenuPage::Tactics && (menu.stage != MenuStage::Overview) && menu.stage != MenuStage::Recipient) {
        v.cursor(out, 0, 16 + menu.action * 16, presentation.frame, false);
        if(menu.stage == MenuStage::Transfer)
            v.cursor(out, 8 + (menu.row & 1) * 112, 112 + ((menu.row - menu.first) / 2) * 16, presentation.frame,
                     false);
    }
    if(menu.page == MenuPage::Reserve || menu.page == MenuPage::Barracks) {
        auto paintPopupBackdrop = [&](unsigned left, unsigned top, unsigned right, unsigned bottom) {
            for(unsigned y = top; y < bottom; ++y)
                for(unsigned x = left; x < right; ++x) {
                    unsigned px = v.pixel(v.front[(y / 8) * 32 + x / 8], x & 7, y & 7);
                    if(!px) px = v.pixel(s.backMap[(y / 8) * 32 + x / 8], x & 7, y & 7);
                    out[size_t(y) * Viewport::width + Viewport::left + x] = v.palette[px];
                }
        };
        if(menu.stage == MenuStage::Confirm) {
            paintPopupBackdrop(80, 80, 184, 128);
            const char* firstOption = menu.page == MenuPage::Barracks ? "进入队伍" : "换位";
            const char* secondOption = menu.page == MenuPage::Barracks ? "换位" : "移入军营";
            panelUtf8Line(content, out, firstOption, int(Viewport::left) + 102, 88, int(Viewport::left) + 174,
                          v.palette[2]);
            panelUtf8Line(content, out, secondOption, int(Viewport::left) + 102, 104, int(Viewport::left) + 174,
                          v.palette[2]);
        }
        if(!menu.notice.empty()) {
            paintPopupBackdrop(48, 176, 208, 208);
            panelUtf8Line(content, out, menu.notice, int(Viewport::left) + 56, 184, int(Viewport::left) + 200,
                          v.palette[2]);
        }
    }
    if(menu.page == MenuPage::Reserve && menu.partyFrom && (presentation.frame & 3) > 1) {
        const bool rightCol = *menu.partyFrom >= PartyRoster::activeCapacity;
        const unsigned row = *menu.partyFrom % PartyRoster::activeCapacity;
        v.cursor(out, rightCol ? 192 : 40, 16 + int(row) * 48, presentation.frame, true);
    }
    if(menu.page == MenuPage::Barracks && menu.partyFrom && (presentation.frame & 3) > 1) {
        if(*menu.partyFrom / unsigned(PartyRoster::partyCapacity) == menu.row / unsigned(PartyRoster::partyCapacity)) {
            const unsigned local = *menu.partyFrom % unsigned(PartyRoster::partyCapacity);
            const bool rightCol = local >= PartyRoster::activeCapacity;
            const unsigned row = local % PartyRoster::activeCapacity;
            v.cursor(out, rightCol ? 168 : 40, 16 + int(row) * 48, presentation.frame, true);
        }
    }
    if(menu.page == MenuPage::Display) v.cursor(out, 8, 16 + menu.rootRow * 16, presentation.frame, false);
    if(menu.page == MenuPage::Records && (menu.stage != MenuStage::Overview))
        v.cursor(out, menu.action * 48, 8, presentation.frame, false);
    if(showArrow) v.cursor(out, arrowX, arrowY, presentation.frame);
    if(menu.page == MenuPage::Formation && menu.partyFrom && (presentation.frame & 3) > 1)
        v.cursor(out, 140, 18 + *menu.partyFrom * 48, presentation.frame, true);
    if(menu.page == MenuPage::Items && menu.stage == MenuStage::List && menu.armed && *menu.armed >= menu.first &&
       *menu.armed < menu.first + 16 && (presentation.frame & 3) > 1)
        v.cursor(out, 4 + (*menu.armed & 1) * 112, 82 + ((*menu.armed - menu.first) / 2) * 16, presentation.frame,
                 true);
    if(menu.page == MenuPage::Tactics && menu.stage == MenuStage::List && menu.armed && *menu.armed >= menu.first &&
       *menu.armed < menu.first + 12 && (presentation.frame & 3) > 1)
        v.cursor(out, 12 + (*menu.armed & 1) * 112, 114 + ((*menu.armed - menu.first) / 2) * 16, presentation.frame,
                 true);
    return out;
}
void InterfaceView::treasure(const TreasurePresentation& presentation, std::vector<uint32_t>& out,
                             const TileAtlas& frame, const TileAtlas& cursor) const {
    const auto& treasure = presentation.state;
    Plane v(content, *this->assets, false, menuTiles);
    v.tiles.resize(std::max(v.tiles.size(), 0x500 * tilePixelCount + frame.pixels.size()));
    std::copy(frame.pixels.begin(), frame.pixels.end(), v.tiles.begin() + 0x500 * tilePixelCount);
    for(unsigned i = 0; i < 64; ++i) v.palette[i] = presentation.palette[i];
    const auto& a = assets->treasure;
    auto panel = [&](TileMapView words, unsigned width, unsigned height, unsigned left, unsigned top) {
        for(unsigned y = 0; y < height * 8; ++y)
            for(unsigned x = 0; x < width * 8; ++x) {
                const auto& cell = words[(y / 8) * width + x / 8];
                const bool textArea =
                    (cell.tile >= 0x540 && cell.tile < 0x558) || (cell.tile >= 0x5a0 && cell.tile < 0x5c0);
                const unsigned p = textArea ? cell.paletteBank * 16 + 9 : v.pixel(cell, x & 7, y & 7);
                if(p) out[(top + y) * 320 + left + x] = v.palette[p];
            }
    };
    const auto textTile = v.allocateTiles(4);
    auto text = [&](GlyphListView glyphs, unsigned left, unsigned top, unsigned limit) {
        const auto page = textPage(glyphs, int(limit * 16), presentation.frame, false);
        for(size_t i = page.first; i < page.end; ++i) {
            v.glyph(glyphs[i], textTile, 15);
            for(unsigned y = 0; y < 16; ++y)
                for(unsigned x = 0; x < 16; ++x) {
                    unsigned p = v.pixel(TileCell{ uint16_t(textTile + (y / 8) * 2 + x / 8) }, x & 7, y & 7);
                    out[(top + y) * 320 + left + (i - page.first) * 16 + x] = v.palette[32 + (p ? p : 9)];
                }
        }
    };
    panel(a.popup, 14, 4, 104, 32);
    const auto& reward = treasure.reward;
    std::vector<uint32_t> glyphs;
    if(reward.kind == RewardKind::Cash) {
        static constexpr unsigned cashTiers[] = { 100, 200, 500, 800, 1000, 2000, 5000, 10000, 20000, 50000, 100000 };
        const auto tier = std::find(std::begin(cashTiers), std::end(cashTiers), reward.amount);
        if(tier != std::end(cashTiers))
            glyphs = assets->cashSkillNames.at(size_t(tier - std::begin(cashTiers)));
        else {
            v.number(reward.amount, 12, 11, 0);
            for(unsigned y = 0; y < 16; ++y)
                for(unsigned x = 0; x < 96; ++x) {
                    const auto ink = v.pixel(v.front[(y / 8) * 32 + x / 8], x % 8, y % 8);
                    out[(40 + y) * 320 + 112 + x] = v.palette[32 + (ink ? 15 : 9)];
                }
        }
    } else if(reward.kind == RewardKind::Item) {
        glyphs = assets->itemNames.at(reward.id);
    } else if(reward.kind == RewardKind::Tactic) {
        glyphs = assets->skillNames.at(reward.id);
    } else {
        glyphs = assets->keyNameGlyphs.at(reward.id);
    }
    text(glyphs, 112, 40, 6);
    if((treasure.stage == TreasureStage::Recipient)) {
        panel(a.selection, 6, 10, 136, 64);
        for(unsigned i = 0; i < 4; ++i) {
            unsigned id = presentation.recipientSprites[i];
            if(imagesForWorld(id)) text(uiForWorld(id).nameGlyphs, 144, 72 + i * 16, 2);
        }
        for(unsigned y = 0; y < 16; ++y)
            for(unsigned x = 0; x < 16; ++x) {
                unsigned tile = (x / 8) * 2 + y / 8, p = cursor.pixel(tile, x % 8, y % 8);
                if(p)
                    out[(72 + treasure.recipient * 16 + y) * 320 + 128 + ((presentation.frame & 15) > 7 ? 4 : 0) + x] =
                        v.palette[32 + p];
            }
    }
}
}
