#include "tt/render/interface_view.hpp"
#include "interface_plane.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
InterfaceView::InterfaceView(const Content& content)
    : content(content), assets(content.interfaceAssets()), menuTiles(buildTiles(false)), shopTiles(buildTiles(true)) {}
std::array<std::uint8_t, 65536> InterfaceView::buildTiles(bool shop) const {
    std::array<std::uint8_t, 65536> tiles{};
    const auto& data = *this->assets->definitions;
    const auto& banks = this->assets->banks;
    auto load = [&](const Json& bank, unsigned tile) {
        const auto& bytes = banks.at(bank.at("file"));
        if(tile * 32 + bytes.size() > tiles.size()) throw std::runtime_error("Interface bank exceeds tile atlas");
        std::copy(bytes.begin(), bytes.end(), tiles.begin() + tile * 32);
    };
    load(data.at("shop").at("ui_tiles"), 0x140);
    load(data.at("shop").at("back_tiles"), 0x500);
    const auto& labels = data.at(shop ? "shop" : "menu").at("labels");
    for(unsigned i = 0; i < labels.size() && labels.at(i).get<unsigned>(); ++i)
        rasterGlyph(tiles, content, labels.at(i).get<unsigned>(), 4 + i * 4);
    return tiles;
}
const Json& InterfaceView::uiForWorld(unsigned actor) const {
    const auto* presentation = assets->characterResources->forWorldActor(actor);
    if(!presentation) throw std::runtime_error("Unknown character interface actor");
    return presentation->at("ui");
}
const SpriteBank* InterfaceView::imagesForWorld(unsigned actor) const {
    const auto* presentation = assets->characterResources->forWorldActor(actor);
    if(!presentation) return nullptr;
    const std::string file = presentation->at("ui").at("file").get<std::string>();
    auto found = characterImages.find(file);
    if(found == characterImages.end())
        found = characterImages.emplace(file, SpriteBank(*assets->characterResources, file)).first;
    return &found->second;
}
unsigned InterfaceView::imageSpacing(const std::array<uint8_t, 8>& actors, const char* field) const {
    unsigned spacing = 32;
    for(unsigned actor : actors)
        if(imagesForWorld(actor)) spacing = std::min(spacing, uiForWorld(actor).at(field).get<unsigned>());
    return spacing;
}
std::vector<uint32_t> InterfaceView::menu(const MenuPresentation& presentation) const {
    const auto& definitions = *this->assets->definitions;
    const auto& menu = presentation.state;
    Plane v(content, *this->assets, false, menuTiles);
    const auto& a = definitions.at("menu");
    const auto& s = definitions.at("shop");
    for(const auto& presentation : assets->characterResources->presentations()) {
        const auto& ui = presentation.at("ui");
        for(unsigned i = 0; i < 2; ++i) v.glyph(ui.at("name_glyphs").at(i), ui.at("glyph_tiles").at(i));
    }
    struct Portrait {
        const SpriteBank* images;
        int x, y;
        const char* frame;
    };
    std::vector<Portrait> portraits;
    auto portrait = [&](unsigned id, int x, int y, const char* frame = "menu") {
        if(const auto* images = imagesForWorld(id)) portraits.push_back({ images, x * 8, y * 8, frame });
    };
    auto partyLayout = [&](unsigned capacity) {
        const unsigned reserveCount =
            capacity > PartyRoster::activeCapacity ? capacity - PartyRoster::activeCapacity : 0;
        const unsigned columns = 1 + (reserveCount + PartyRoster::activeCapacity - 1) / PartyRoster::activeCapacity;
        std::vector<std::pair<unsigned, unsigned>> result;
        unsigned x = 0;
        for(unsigned column = 0; column < columns; ++column) {
            const unsigned width = 32 / columns + (column < 32 % columns ? 1 : 0);
            result.emplace_back(x, width);
            x += width;
        }
        return result;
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
        v.map(uiForWorld(character.sprite).at("name_map"), 4, 2, x, y);
        v.map(a.at("status"), 7, 3, x, y + 2);
        const unsigned dim = !c.hp;
        // The two label tiles end at x+1. The slash uses x+6, and the frame starts at x+10.
        v.small(c.level, 4, x + 5, y + 2, dim);
        v.small(c.hp, 4, x + 5, y + 3, dim);
        v.small(c.maxHp, 3, x + 9, y + 3, dim);
        v.small(c.mp, 4, x + 5, y + 4, dim);
        v.small(c.maxMp, 3, x + 9, y + 4, dim);
    };
    auto root = [&] {
        v.frame(2, 1, 5, 19);
        v.frame(2, 22, 9, 3);
        v.frame(12, 1, 18, 24);
        v.map(a.at("root_map"), 4, 18, 3, 2);
        v.number(presentation.gold, 7, 9, 23);
        v.map(s.at("currency"), 1, 2, 10, 23);
        for(unsigned i = 0; i < 4; ++i) {
            if(!presentation.actors[i].present) break;
            int y = 2 + i * 6;
            portrait(presentation.actors[i].sprite, presentation.actors[i].rear ? 15 : 13, y);
            summary(i, 20, y);
        }
    };
    int arrowX = 8, arrowY = 16 + int(menu.row) * 16;
    bool showArrow = true;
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
        v.map(a.at("use_name"), 8, 2, 3, 2);
        v.number(quantity, 2, 4, 6, 0, true);
        auto out = finish();
        const bool group =
            menu.page == MenuPage::Items ? presentation.selectedItemGroup : presentation.selectedTacticGroup;
        if(group) {
            for(unsigned i = 0; i < 4 && presentation.actors[i].sprite; ++i)
                v.cursor(out, 136, 16 + i * 48, presentation.frame);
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
        v.map(a.at("root_map"), 4, 2, 3, 2, 24);
        portrait(actor, 14, 2);
        summary(actorSeat, 20, 2);
        v.map(a.at("status_map"), 12, 17, 14, 8);
        v.map(a.at("status_left"), 8, 17, 3, 8);
        v.clear(14, 20, 16, 2);
        const auto gear = c->equipmentStats;
        const uint64_t base[] = { c->strength, c->defense, c->intelligence, c->speed };
        const int contributions[] = { gear.attack, gear.defense, gear.intelligence, gear.speed };
        for(unsigned i = 0; i < 4; ++i) {
            v.number(base[i], 3, 23, 8 + i * 3);
            v.number(unsigned(std::abs(contributions[i])), 3, 29, 8 + i * 3, contributions[i] < 0 ? 1 : 0);
            if(contributions[i] < 0) v.map(a.at("minus"), 1, 2, 27, 17);
        }
        v.number(c->remainingXp, 5, 29, 23);
        v.text(definitions.at("skill_names").at(11), 0x200);
        unsigned skillTile = 0x210;
        for(auto skill : c->specialSkills) {
            if(skillTile >= 0x260) break;
            v.text(this->assets->skillNames.at(skill), skillTile);
            skillTile += 16;
        }
        if(menu.stage != MenuStage::Overview && !c->traits.empty()) {
            v.clear(0, 7, 32, 20);
            v.frame(0, 7, 31, 19);
            showArrow = false;
        } else if(!c->traits.empty()) {
            const unsigned selectedTrait = menu.row % unsigned(c->traits.size());
            arrowX = 144 + int(selectedTrait) * 48;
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
        v.map(a.at("root_map"), 4, 2, 2, 2);
        v.map(a.at("actions"), 18, 2, 10, 2);
        v.map(a.at("description"), 28, 2, 2, 6);
        v.map(a.at("bag_map"), 22, 16, 5, 10);
        const auto& entries = presentation.bagEntries;
        unsigned first = menu.first;
        for(unsigned i = 0; i < 16 && first + i < entries.size(); ++i) {
            const auto& entry = entries[first + i];
            v.item(entry.item, entry.quantity, 0x200 + i * 16, 3 + (i & 1) * 14, 10 + (i / 2) * 2, true);
        }
        if(menu.stage == MenuStage::Overview) {
            arrowX = 64 + int(menu.action) * 56;
            arrowY = 16;
        } else {
            unsigned index = menu.row;
            arrowX = 8 + int(index & 1) * 112;
            arrowY = 80 + int((index - first) / 2) * 16;
            unsigned id = entries.at(index).item;
            if(menu.stage == MenuStage::Confirm)
                v.text(definitions.at("prompts").at(0), 0x320, 14);
            else if(const auto it = this->assets->itemDescriptions.find(id); it != this->assets->itemDescriptions.end())
                v.text(it->second, 0x320, 14);
        }
    } else if(menu.page == MenuPage::Equipment && c) {
        v.frame(1, 1, 29, 7);
        v.frame(1, 9, 29, 3);
        v.frame(1, 13, 29, 13);
        v.map(a.at("equipment"), 20, 6, 4, 2);
        v.map(a.at("attributes"), 10, 11, 17, 14);
        v.map(a.at("description"), 28, 2, 2, 10);
        for(unsigned i = 0; i < 6; ++i) {
            unsigned id = c->equipmentItems[i];
            const auto iconIt = this->assets->itemIcons.find(id);
            unsigned type = iconIt != this->assets->itemIcons.end() ? iconIt->second : 0;
            v.name(id, 0x358 + i * 16);
            if(id && type && type <= 12)
                v.map(s.at("icons"), 2, 2, a.at("icon_xy").at(i * 2), a.at("icon_xy").at(i * 2 + 1), (type - 1) * 4);
        }
        const auto gear = c->equipmentStats;
        const int contributions[] = { gear.attack, gear.defense, gear.intelligence, gear.speed };
        for(unsigned i = 0; i < 4; ++i) {
            v.number(unsigned(std::abs(contributions[i])), 3, 25, 14 + i * 3, contributions[i] < 0 ? 1 : 0);
            if(contributions[i] < 0) v.map(a.at("minus"), 1, 2, 23, 23);
        }
        arrowX = oamToScreen(a.at("cursor_xy").at(menu.field * 2).get<int>());
        arrowY = oamToScreen(a.at("cursor_xy").at(menu.field * 2 + 1).get<int>());
        unsigned id = c->equipmentItems[menu.field];
        if((menu.stage != MenuStage::Overview)) {
            const auto& rows = c->equipmentOptions;
            v.map(a.at("candidate_map"), 8, 12, 5, 14);
            for(unsigned i = 0; i < 6 && menu.first + i < rows.size(); ++i)
                if(rows[menu.first + i])
                    v.item(rows[menu.first + i]->item, rows[menu.first + i]->quantity, 0x200 + i * 16, 3, 14 + i * 2);
            if(menu.row < rows.size()) {
                const auto entry = rows[menu.row];
                id = entry ? entry->item : 0;
                const auto candidate = c->equipmentPreview ? *c->equipmentPreview : gear;
                const int values[] = { candidate.attack, candidate.defense, candidate.intelligence, candidate.speed },
                          current[] = { gear.attack, gear.defense, gear.intelligence, gear.speed };
                for(unsigned i = 0; i < 4; ++i) {
                    v.number(unsigned(std::abs(values[i])), 3, 29, 14 + i * 3,
                             values[i] < current[i]   ? 1
                             : values[i] > current[i] ? 2
                                                      : 0);
                    if(values[i] < 0) v.map(a.at("minus"), 1, 2, 27, 23);
                }
            }
            arrowX = 8;
            arrowY = 112 + int(menu.row - menu.first) * 16;
        }
        if(const auto it = this->assets->itemDescriptions.find(id); it != this->assets->itemDescriptions.end())
            v.text(it->second, 0x320, 14);
    } else if(menu.page == MenuPage::Tactics && c) {
        v.frame(1, 1, 5, 7);
        v.frame(7, 1, 23, 7);
        v.frame(1, 9, 29, 3);
        v.frame(1, 13, 29, 13);
        v.map(definitions.at("tactics").at("actions"), 4, 6, 2, 2);
        portrait(actor, 9, 3);
        summary(actorSeat, 15, 3);
        v.map(a.at("description"), 28, 2, 2, 10);
        v.map(a.at("bag_map"), 22, 12, 5, 14);
        const auto& skills = c->tactics;
        unsigned first = menu.first;
        for(unsigned i = 0; i < 12 && i + first < skills.size(); ++i) {
            unsigned id = skills[i + first];
            const auto nameIt = this->assets->skillNames.find(id);
            unsigned kind = 0, cost = 0;
            if(nameIt != this->assets->skillNames.end()) {
                kind = this->assets->skillIcons.at(id);
                cost = this->assets->skillCosts.at(id);
                v.text(nameIt->second, 0x200 + i * 16, 4, !kind && cost <= c->mp ? 2 : 3);
                v.map(definitions.at("tactics").at("icons"), 2, 2, 3 + (i & 1) * 14, 14 + (i / 2) * 2, kind * 4);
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
                v.text(definitions.at("prompts").at(menu.stage == MenuStage::Confirm ? 0 : menu.prompt), 0x320, 14);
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
                    v.map(uiForWorld(presentation.actors[i].sprite).at("name_map"), 4, 2, 8, 2 + row * 2);
                    ++row;
                }
            }
            if(menu.stage == MenuStage::Transfer) {
                arrowX = 48;
                arrowY = 16 + int(menu.recipient) * 16;
            }
        }
    } else if(menu.page == MenuPage::Keys) {
        v.frame(1, 1, 29, 25);
        v.map(a.at("key_map"), 28, 24, 2, 2);
        for(const auto& item : presentation.keyItems)
            if(!item.empty() && item.id < 10)
                v.text(definitions.at("key_names").at(item.id), 0x200 + item.position * 16);
        showArrow = false;
    } else if(menu.page == MenuPage::Reserve) {
        const unsigned capacity = unsigned(presentation.actors.size());
        const auto layout = partyLayout(capacity);
        for(const auto& [x, width] : layout) v.frame(int(x), 1, width, 26);
        for(unsigned slot = 0; slot < capacity; ++slot) {
            const auto& member = presentation.actors[slot];
            if(!member.present) continue;
            unsigned column = 0, row = 0;
            if(slot >= PartyRoster::activeCapacity) {
                const unsigned reserve = slot - PartyRoster::activeCapacity;
                column = 1 + reserve / PartyRoster::activeCapacity;
                row = reserve % PartyRoster::activeCapacity;
            } else
                row = slot;
            const int x = int(layout.at(column).first), y = 2 + int(row * 6);
            const int contentX = x + (layout.at(column).second < 11 ? 3 : 4);
            portrait(member.sprite, x, y + 1, "record");
            v.map(uiForWorld(member.sprite).at("name_map"), 4, 2, contentX, y + 1);
            v.map(a.at("status"), 7, 3, contentX, y + 3);
            v.small(member.level, 3, contentX + 4, y + 3);
            v.small(member.maxHp, 3, contentX + 4, y + 4);
            v.small(member.maxMp, 3, contentX + 4, y + 5);
        }
        unsigned column = 0, row = 0;
        if(menu.row >= PartyRoster::activeCapacity) {
            const unsigned reserve = menu.row - PartyRoster::activeCapacity;
            column = 1 + reserve / PartyRoster::activeCapacity;
            row = reserve % PartyRoster::activeCapacity;
        } else
            row = menu.row;
        arrowX = int(layout.at(column).first) * 8 + 4;
        arrowY = (2 + int(row * 6)) * 8 + 16;
    } else if(menu.page == MenuPage::Display) {
        root();
        v.frame(2, 20, 9, 5);
        v.map(a.at("display_map"), 8, 4, 3, 21);
        arrowX = 8;
        arrowY = 168 + int(menu.row) * 16;
    } else if(isRecordPage(menu.page)) {
        const bool loadOnly = menu.page == MenuPage::LoadRecords;

        v.frame(1, 0, loadOnly ? 5 : 11, 3);

        if(loadOnly) {
            Json label = Json::array();
            for(unsigned row = 0; row < 2; ++row)
                for(unsigned col = 6; col < 10; ++col) label.push_back(a.at("record_actions").at(row * 10 + col));
            v.map(label, 4, 2, 2, 1);
        }

        else
            v.map(a.at("record_actions"), 10, 2, 2, 1);

        for(unsigned slot = 0; slot < 3; ++slot) {
            unsigned y = 5 + slot * 8;
            v.frame(1, y - 1, 29, 7);
            v.map(a.at("record_time"), 12, 2, 6, y);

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
    if(isRecordPage(menu.page))
        for(unsigned slot = 0; slot < 3; ++slot) {
            const auto& record = menu.recordPreviews[slot];
            if(!record.valid) continue;
            const std::string label = "第" + std::to_string(record.playthrough) + "周目";
            panelUtf8Line(content, out, label, 208, (5 + slot * 8) * 8, 272, v.palette[2]);
        }
    if(menu.page == MenuPage::Status && c) {
        if(menu.stage == MenuStage::Overview) {
            panelUtf8Line(content, out, "特性", 144, 160, 176, v.palette[2]);
            for(size_t i = 0; i < std::min<size_t>(2, c->traits.size()); ++i) {
                const auto& trait = c->traits[i];
                panelUtf8Line(content, out, trait.name, 192 + int(i) * 48, 160, 272,
                              trait.unlocked ? v.palette[2] : v.palette[3]);
            }
        } else if(!c->traits.empty()) {
            const auto& trait = c->traits[menu.row % c->traits.size()];
            const std::string status = trait.unlocked ? " 已解锁" : (" " + std::to_string(trait.minLevel) + "级解锁");
            panelUtf8Line(content, out, trait.name, 40, 64, 280, v.palette[2]);
            panelUtf8Line(content, out, status, 40 + int(utf8Glyphs(trait.name).size()) * 16, 64, 280,
                          trait.unlocked ? v.palette[2] : v.palette[3]);
            panelUtf8Wrapped(content, out, trait.description, 40, 82, 240, 8, v.palette[2]);
        }
    }

    if(isRecordPage(menu.page))
        for(unsigned slot = 0; slot < 3; ++slot) {
            const auto& record = menu.recordPreviews[slot];

            const auto& recordActors = presentation.recordActors[slot];
            const unsigned spacing = imageSpacing(recordActors, "record_spacing");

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
        v.cursor(out, oamToScreen(a.at("cursor_xy").at(menu.field * 2).get<int>()),
                 oamToScreen(a.at("cursor_xy").at(menu.field * 2 + 1).get<int>()), presentation.frame, false);
    if(menu.page == MenuPage::Tactics && (menu.stage != MenuStage::Overview) && menu.stage != MenuStage::Recipient) {
        v.cursor(out, 0, 16 + menu.action * 16, presentation.frame, false);
        if(menu.stage == MenuStage::Transfer)
            v.cursor(out, 8 + (menu.row & 1) * 112, 112 + ((menu.row - menu.first) / 2) * 16, presentation.frame,
                     false);
    }
    if(menu.page == MenuPage::Reserve && menu.partyFrom != 255 && (presentation.frame & 3) > 1) {
        unsigned column = 0, row = 0;
        if(menu.partyFrom >= PartyRoster::activeCapacity) {
            const unsigned reserve = menu.partyFrom - PartyRoster::activeCapacity;
            column = 1 + reserve / PartyRoster::activeCapacity;
            row = reserve % PartyRoster::activeCapacity;
        } else
            row = menu.partyFrom;
        const auto layout = partyLayout(unsigned(presentation.actors.size()));
        v.cursor(out, int(layout.at(column).first) * 8 + 4, (2 + int(row * 6)) * 8 + 16, presentation.frame, true);
    }
    if(menu.page == MenuPage::Display) v.cursor(out, 8, 16 + menu.rootRow * 16, presentation.frame, false);
    if(menu.page == MenuPage::Records && (menu.stage != MenuStage::Overview))
        v.cursor(out, menu.action * 48, 8, presentation.frame, false);
    if(showArrow) v.cursor(out, arrowX, arrowY, presentation.frame);
    if(menu.page == MenuPage::Formation && menu.partyFrom != 255 && (presentation.frame & 3) > 1)
        v.cursor(out, 140, 18 + menu.partyFrom * 48, presentation.frame, true);
    if(menu.page == MenuPage::Items && menu.stage == MenuStage::List && menu.armed != 255 && menu.armed >= menu.first &&
       menu.armed < menu.first + 16 && (presentation.frame & 3) > 1)
        v.cursor(out, 12 + (menu.armed & 1) * 112, 82 + ((menu.armed - menu.first) / 2) * 16, presentation.frame, true);
    if(menu.page == MenuPage::Tactics && menu.stage == MenuStage::List && menu.armed != 255 &&
       menu.armed >= menu.first && menu.armed < menu.first + 12 && (presentation.frame & 3) > 1)
        v.cursor(out, 12 + (menu.armed & 1) * 112, 114 + ((menu.armed - menu.first) / 2) * 16, presentation.frame,
                 true);
    return out;
}
void InterfaceView::treasure(const TreasurePresentation& presentation, std::vector<uint32_t>& out,
                             const std::vector<uint8_t>& frame, const std::vector<uint8_t>& cursor) const {
    const auto& definitions = *this->assets->definitions;
    const auto& treasure = presentation.state;
    Plane v(content, *this->assets, false, menuTiles);
    std::copy(frame.begin(), frame.end(), v.tiles.begin() + 0x500 * 32);
    for(unsigned i = 0; i < 64; ++i) v.palette[i] = mdColorToRgb(presentation.palette[i]);
    const auto& a = definitions.at("treasure");
    auto panel = [&](const Json& words, unsigned width, unsigned height, unsigned left, unsigned top) {
        for(unsigned y = 0; y < height * 8; ++y)
            for(unsigned x = 0; x < width * 8; ++x) {
                const unsigned attr = words.at((y / 8) * width + x / 8), tile = attr & 2047;
                const bool textArea = (tile >= 0x540 && tile < 0x558) || (tile >= 0x5a0 && tile < 0x5c0);
                const unsigned p = textArea ? ((attr >> 13) & 3) * 16 + 9 : v.pixel(attr, x & 7, y & 7);
                if(p) out[(top + y) * 320 + left + x] = v.palette[p];
            }
    };
    auto text = [&](const Json& glyphs, unsigned left, unsigned top, unsigned limit) {
        for(unsigned i = 0; i < std::min(unsigned(glyphs.size()), limit); ++i) {
            v.glyph(glyphs.at(i), 0x100, 15);
            for(unsigned y = 0; y < 16; ++y)
                for(unsigned x = 0; x < 16; ++x) {
                    unsigned p = v.pixel(0x100 + (y / 8) * 2 + x / 8, x & 7, y & 7);
                    out[(top + y) * 320 + left + i * 16 + x] = v.palette[32 + (p ? p : 9)];
                }
        }
    };
    panel(a.at("popup"), 14, 4, 104, 32);
    const auto& reward = treasure.reward;
    Json glyphs;
    if(reward.kind == RewardKind::Cash) {
        static constexpr unsigned cashTiers[] = { 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000 };
        unsigned cashIndex = 0;
        for(unsigned i = 0; i < 10; ++i)
            if(reward.amount == cashTiers[i]) {
                cashIndex = i;
                break;
            }
        glyphs = definitions.at("skill_names").at(cashIndex);
    } else if(reward.kind == RewardKind::Item) {
        for(const auto& glyph : this->assets->itemNames.at(reward.id)) glyphs.push_back(glyph);
    } else if(reward.kind == RewardKind::Tactic) {
        for(const auto& glyph : this->assets->skillNames.at(reward.id)) glyphs.push_back(glyph);
    } else {
        for(auto glyph : definitions.at("key_names").at(reward.id)) glyphs.push_back(glyph);
    }
    text(glyphs, 112, 40, 6);
    if((treasure.stage == TreasureStage::Recipient)) {
        panel(a.at("selection"), 6, 10, 136, 64);
        for(unsigned i = 0; i < 4; ++i) {
            unsigned id = presentation.recipientSprites[i];
            if(imagesForWorld(id)) text(uiForWorld(id).at("name_glyphs"), 144, 72 + i * 16, 2);
        }
        for(unsigned y = 0; y < 16; ++y)
            for(unsigned x = 0; x < 16; ++x) {
                unsigned tile = (x / 8) * 2 + y / 8, p = cursor.at(tile * 32 + (y % 8) * 4 + (x % 8) / 2);
                p = x & 1 ? p & 15 : p >> 4;
                if(p)
                    out[(72 + treasure.recipient * 16 + y) * 320 + 128 + ((presentation.frame & 15) > 7 ? 4 : 0) + x] =
                        v.palette[32 + p];
            }
    }
}
}
