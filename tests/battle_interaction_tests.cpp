#include "tt/world/session.hpp"
#include "../src/render/battle_render_common.hpp"
#include "tt/content/battle_art_catalog.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/render/effect_motion.hpp"
#include "tt/render/palette.hpp"
#include "tt/render/pixel_ops.hpp"
#include "tt/render/interface_view.hpp"
#include "tt/ui/battle_hud_model.hpp"
#include "battle_menu_observation.hpp"
#include "world_view_fixture.hpp"
#include "inventory_fixture.hpp"
#include "story_checkpoint_fixture.hpp"
#include "source_fixture_bundle.hpp"
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <functional>
#include <memory>

namespace {
using tt::Json;
void check(bool ok, const std::string& message) {
    if(!ok) throw std::runtime_error(message);
}
void verifyWideEffectMotion() {
    tt::TargetShake shake;
    shake.begin({ { 70000, -50000 }, { -70000, 50000 } }, 1);
    shake.step();
    check(shake.displacement() == std::array<int, 2>{ 70000, -50000 }, "Shake displacement wrapped");
    shake.step();
    shake.step();
    check(!shake.active() && shake.displacement() == std::array<int, 2>{ 0, 0 }, "Shake did not finish at its origin");

    tt::EffectPath path;
    path.begin({ { { 70000, -300 } }, false, true, -1 }, 260, 260, 0, true, false);
    int x = -8, y = -1;
    bool present = true, hidden = false;
    for(unsigned tick = 0; tick < 259; ++tick) path.step(x, y, present, hidden);
    check(x == -8 && y == -1 && present, "Effect path period wrapped before its first step");
    path.step(x, y, present, hidden);
    check(x == -70008 && y == -301, "Mirrored effect path truncated a signed displacement");

    tt::EffectLine line;
    x = -65540;
    y = -17;
    int depth = 8;
    line.begin(65548, 301, 257, false);
    unsigned frames = 0;
    while(line.active() && frames < 600) {
        line.step(x, y, depth);
        ++frames;
    }
    check(!line.active() && frames == 511 && x == 65548 && y == 301 && depth == 326,
          "Effect line wrapped a signed destination, fractional remainder or travel count");
}

// Observation goes through the session's public views.
Json observe(const tt::WorldSession& w) {
    const auto& m = w.battleMenu();
    Json references = Json::array();
    for(const auto& entry : m.listEntries)
        references.push_back({ { "slot", entry.slot }, { "generation", entry.generation } });
    const auto state = w.observe();
    auto result = tt::test::menuObservation(w.battle(), state.at("inventory"),
                                            Json::array({ unsigned(m.stage), m.actor, m.command, m.target, m.skillIndex,
                                                          m.itemIndex, m.listIds, m.listValues, references }),
                                            m.list);
    result["audio"] = state.at("audio");
    return result;
}

void verifyWideTacticCosts(const tt::Content& official, const tt::fs::path& output) {
    const std::vector<unsigned> ids{ 1, 2, 3, 4, 5, 257 };
    const std::vector<unsigned> costs{ 99, 100, 260, 65535, 65536, UINT32_MAX };
    auto skills = tt::ResourceBundle(official).json("skills.json");
    auto& definitions = skills.at("skills");
    const auto original =
        std::find_if(definitions.begin(), definitions.end(), [](const auto& row) { return row.at("id") == 1; });
    check(original != definitions.end(), "Missing base heal tactic");
    auto wide = *original;
    wide["id"] = ids.back();
    wide["presentation_skill"] = 1;
    definitions.push_back(std::move(wide));
    for(size_t i = 0; i < ids.size(); ++i) {
        const auto found = std::find_if(definitions.begin(), definitions.end(),
                                        [&](const auto& row) { return row.at("id") == ids[i]; });
        check(found != definitions.end(), "Missing HUD fixture tactic");
        (*found)["mp_cost"] = costs[i];
    }
    const auto fixture =
        tt::test::sourceFixtureBundle(official.root, output / "test-output" / "wide-tactic-cost",
                                      { { "schema", 2 }, { "resources", { { "skills.json", std::move(skills) } } } });
    const tt::Content content(fixture);
    tt::BattleSession session(content);
    const auto& battle = session.runtime();
    tt::PartyRoster party(battle.rules);
    party.recruit(1);
    auto hero = party.character(1);
    hero.mp = hero.maxMp = UINT32_MAX;
    hero.tactics.fill(0);
    for(size_t i = 0; i < ids.size(); ++i) hero.tactics[i] = ids[i];
    party.replaceRecord(1, hero);
    check(battle.rules.skill(1).mpCost == costs.front() && battle.rules.skill(ids.back()).mpCost == costs.back() &&
              !battle.rules.definitions().hasSkill(256),
          "Sparse tactic IDs aliased or filled an undeclared ID");

    tt::BattlePrepared prepared;
    prepared.setup = battle.rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, prepared.random);
    for(unsigned slot = 1; slot < 8; ++slot) prepared.setup.clock.pause(slot);
    prepared.setup.clock.markReady(0);
    prepared.menuMemory[0].command = tt::battleCommandGridIndex(tt::BattleCommandKind::Tactic);
    prepared.menuMemory[0].skill = ids.back();
    session.beginPrepared(party, prepared);
    for(unsigned frame = 0; frame < 400 && battle.phase == tt::BattlePhase::Opening; ++frame) session.step();
    check(battle.phase == tt::BattlePhase::Running, "HUD fixture did not finish the battle opening");

    tt::BattleInteraction interaction(session);
    tt::InputTracker keyboard;
    const auto press = [&] {
        interaction.step(keyboard.sample(tt::InputAction::Confirm), false);
        for(unsigned frame = 0; frame < 180; ++frame) {
            interaction.step(keyboard.sample({}), false);
            if(!battle.menuPresentation.busy()) return;
        }
        throw std::runtime_error("Tactic cost HUD transition did not finish");
    };
    press();
    check(interaction.state().stage == tt::BattleMenuStage::Command &&
              interaction.state().command == tt::BattleCommandKind::Tactic,
          "HUD fixture could not open the tactic command");
    press();
    auto hud = tt::buildBattleHud(battle, interaction.state());
    check(hud.stage == tt::BattleMenuStage::List && hud.menu.listTextReady && hud.menu.ring == 0 &&
              hud.listIds == ids && hud.listValues == costs && interaction.state().skillIndex == ids.size() - 1,
          "The real tactic menu lost a cost before drawing the HUD");

    const tt::InterfaceView view(content);
    auto background = battle.render();
    const auto pixels = view.battle(hud, background, false);
    auto zeroHud = hud;
    std::fill(zeroHud.listValues.begin(), zeroHud.listValues.end(), 0);
    background = battle.render();
    const auto reference = view.battle(zeroHud, background, false);
    const auto interface = content.interfaceAssets();
    const auto& art = interface->battle;

    // Read the original 99 glyphs from the shipped sheet. For expanded
    // values compare every bit of the expected 3x5 digit strokes.
    constexpr std::array<std::array<unsigned, 5>, 12> expectedShapes{ {
        { 7, 5, 5, 5, 7 },
        { 2, 6, 2, 2, 7 },
        { 7, 1, 7, 4, 7 },
        { 7, 1, 7, 1, 7 },
        { 5, 5, 7, 1, 1 },
        { 7, 4, 7, 1, 7 },
        { 7, 4, 7, 5, 7 },
        { 7, 1, 2, 2, 2 },
        { 7, 5, 7, 5, 7 },
        { 7, 5, 7, 1, 7 },
        { 5, 5, 6, 5, 5 },
        { 5, 7, 5, 5, 5 },
    } };
    const std::array<std::string_view, 6> labels{ "99", "100", "260", "65535", "65536", "4294M" };
    std::vector<bool> costPixels(pixels.size(), false);
    for(size_t logical = 0; logical < costs.size(); ++logical) {
        check(hud.menu.displayedList.rows[logical] == int(logical), "Tactic cost row is not visible");
        const auto base = art.listDigitTileBase + logical * 4;
        const auto label = labels[logical];
        unsigned count = 0;
        for(unsigned subTile = 0; subTile < 4; ++subTile) {
            const auto cell = std::find_if(art.listMap.begin(), art.listMap.end(),
                                           [&](const auto& entry) { return entry.tile == base + subTile; });
            check(cell != art.listMap.end(), "Tactic cost tile is missing from the layout");
            const auto index = size_t(cell - art.listMap.begin());
            const auto left = 32 + (11 + index % 21) * 8;
            const auto top = (19 + index / 21) * 8;
            for(unsigned y = 0; y < 8; ++y)
                for(unsigned x = 0; x < 8; ++x) {
                    const auto at = (top + y) * 320 + left + x;
                    costPixels[at] = true;
                    const auto sourceX = cell->flipX ? 7 - x : x;
                    const auto sourceY = cell->flipY ? 7 - y : y;
                    const auto column = subTile / 2 * 8 + sourceX;
                    const auto row = subTile % 2 * 8 + sourceY;
                    unsigned ink = 0;
                    if(logical == 0) {
                        ink = interface->battleListDigits.at((9 * 2 + subTile % 2) * 64 + sourceY * 8 + sourceX);
                    } else if(row >= 3 && row < 13) {
                        const auto advance = label.size() == 5 ? 3u : 4u;
                        const auto start = 16 - (label.size() - 1) * advance - 3;
                        for(size_t digit = 0; digit < label.size(); ++digit) {
                            const auto anchor = start + digit * advance;
                            const auto glyph = label[digit] == 'M' ? 11u : unsigned(label[digit] - '0');
                            if(column >= anchor && column < anchor + 3 &&
                               (expectedShapes[glyph][(row - 3) / 2] & (4u >> (column - anchor))))
                                ink = 3;
                        }
                    }
                    const auto expected = ink            ? hud.palette->at(cell->paletteBank * 16 + ink)
                                          : logical == 0 ? hud.palette->at(0)
                                                         : reference[at];
                    if(pixels[at] != expected)
                        throw std::runtime_error("Tactic cost " + std::string(label) + " differs at glyph pixel " +
                                                 std::to_string(column) + "," + std::to_string(row));
                    count += pixels[at] != reference[at];
                }
        }
        check(count != 0, "The tactic cost was invisible");
    }
    for(size_t i = 0; i < pixels.size(); ++i)
        check(costPixels[i] || pixels[i] == reference[i], "Tactic cost drawing changed an adjacent HUD field");
}

void verifyWideInspectionNumbers(const tt::Content& content) {
    const auto art = content.battleArtCatalog();
    const auto* inspection = art->skillEffect(29);
    check(inspection != nullptr, "Missing inspection effect definition");
    const auto& hiddenEnemies = inspection->hiddenEnemies;
    uint64_t maxVisibleHp = 0, maxVisibleMp = 0;
    for(unsigned cycle = 1; cycle <= 5; ++cycle) {
        const auto catalog = content.combatCatalog(cycle);
        check(catalog->enemies.size() == 142, "Inspection sweep did not cover all enemy definitions");
        unsigned hiddenCount = 0;
        for(const auto& enemy : catalog->enemies) {
            const bool hidden =
                std::find(hiddenEnemies.begin(), hiddenEnemies.end(), int(enemy.id)) != hiddenEnemies.end();
            hiddenCount += hidden;
            for(uint64_t value : { uint64_t(enemy.hp), uint64_t(enemy.maxMp) }) {
                const auto text = tt::inspectionNumberText(value, hidden);
                if(hidden) {
                    check(text == "???", "Inspection revealed a hidden enemy");
                    continue;
                }
                check(text.size() >= 3 && std::stoull(text) == value, "Inspection lost a digit of a visible enemy");
                if(text.size() > 4) {
                    const auto glyph = tt::compactInspectionNumber(text);
                    check(std::any_of(glyph.begin(), glyph.end(), [](auto row) { return row != 0; }),
                          "An expanded inspection number drew no digits");
                }
            }
            if(!hidden) {
                maxVisibleHp = std::max(maxVisibleHp, uint64_t(enemy.hp));
                maxVisibleMp = std::max(maxVisibleMp, uint64_t(enemy.maxMp));
            }
        }
        check(hiddenCount == 50 && catalog->enemies.size() - hiddenCount == 92,
              "Inspection sweep did not exercise the configured 50 hidden and 92 visible enemies");
    }

    const tt::CombatRules rules(content.combatCatalog());
    const auto hero = rules.createCharacter(1, 60);
    tt::BattleView view(content);
    const auto render = [&](unsigned enemyId, uint64_t hp, uint64_t mp) {
        tt::BattlePrepared prepared;
        prepared.setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, prepared.random);
        auto& enemy = prepared.setup.units[4];
        enemy.enemyId = uint16_t(enemyId);
        enemy.type = uint8_t(rules.enemy(enemyId).element);
        enemy.hp = enemy.maxHp = hp;
        enemy.mp = mp;
        view.begin(prepared.setup);
        check(view.skillEffect(prepared.setup, 29, { 4 }, 0), "Inspection animation could not start");
        for(unsigned i = 0; i < 400 && view.activeInspectTraits().empty(); ++i) view.step(prepared.setup);
        check(!view.activeInspectTraits().empty(), "Inspection numbers did not reach the rendered panel");
        return view.render(prepared.setup);
    };
    const auto compareFields = [&](const auto& before, const auto& after, bool hpChanged, bool mpChanged) {
        check(before.size() == 320 * 224 && before.size() == after.size(), "Inspection frame dimensions changed");
        std::array<bool, 2> changed{};
        for(size_t i = 0; i < before.size(); ++i) {
            if(before[i] == after[i]) continue;
            const auto x = i % 320, y = i / 320;
            const bool numberRow =
                y >= tt::inspectionNumberTop && y < tt::inspectionNumberTop + tt::inspectionNumberHeight;
            size_t field = 0;
            for(; field < tt::inspectionNumberLeft.size(); ++field) {
                const auto left = 32 + tt::inspectionNumberLeft[field];
                if(numberRow && x >= left && x < left + tt::inspectionNumberWidth) break;
            }
            check(field < changed.size(), "Inspection number overlapped the labels or another layer");
            changed[field] = true;
        }
        check(changed[0] == hpChanged && changed[1] == mpChanged, "Inspection drew the wrong number fields");
    };
    const auto visible =
        std::find_if(rules.definitions().enemies.begin(), rules.definitions().enemies.end(), [&](const auto& enemy) {
            return std::find(hiddenEnemies.begin(), hiddenEnemies.end(), int(enemy.id)) == hiddenEnemies.end();
        });
    check(visible != rules.definitions().enemies.end() && !hiddenEnemies.empty(), "Missing inspection fixtures");
    const auto maxUint = std::numeric_limits<uint64_t>::max();
    const auto at998 = render(visible->id, 998, 998);
    const auto at999 = render(visible->id, 999, 998);
    const auto at1000 = render(visible->id, 1000, 998);
    compareFields(at998, at999, true, false);
    compareFields(at999, at1000, true, false);
    const auto largestOfficial = render(visible->id, maxVisibleHp, maxVisibleMp);
    compareFields(at1000, largestOfficial, true, true);
    compareFields(largestOfficial, render(visible->id, maxUint, maxUint), true, true);
    compareFields(render(unsigned(hiddenEnemies.front()), 999, 998),
                  render(unsigned(hiddenEnemies.front()), maxUint, maxUint), false, false);
}

void verifyItemToTacticSwitch(const tt::Content& content) {
    constexpr unsigned talisman = 31, tactic = 30;
    tt::Inventory inventory(content);
    check(inventory.add(talisman), "Could not put the Earthquake Talisman in the bag");
    const auto stock = inventory.snapshot();
    tt::BattleSession session(content);
    const auto& battle = session.runtime();
    check(!battle.rules.definitions().hasSkill(talisman), "Expected a battle item without a matching skill ID");
    tt::PartyRoster party(battle.rules);
    party.recruit(1);
    auto hero = party.characterAtLevel(1, 30);
    hero.tactics = { tactic };
    party.replaceRecord(1, hero);

    tt::BattlePrepared prepared;
    prepared.setup =
        battle.rules.prepareBattle(1028, tt::FormationBattle{ 11 }, { { hero, 0, false } }, prepared.random);
    for(unsigned slot = 1; slot < 8; ++slot) prepared.setup.clock.pause(slot);
    prepared.setup.clock.markReady(0);
    prepared.menuMemory[0].command = tt::battleCommandGridIndex(tt::BattleCommandKind::Item);
    session.beginPrepared(party, prepared, &inventory);
    while(battle.phase == tt::BattlePhase::Opening) session.step();

    tt::BattleInteraction interaction(session);
    const auto tap = [&](tt::InputAction button) {
        interaction.step({ button, button }, false);
        for(unsigned frame = 0; frame < 180; ++frame) {
            interaction.step({}, false);
            if(!battle.menuPresentation.busy()) return;
        }
        throw std::runtime_error("Item-to-tactic panel transition did not finish");
    };
    const auto& menu = interaction.state();
    tap(tt::InputAction::Confirm);
    tap(tt::InputAction::Confirm);
    check(menu.stage == tt::BattleMenuStage::List && menu.listIds == std::vector<unsigned>{ talisman },
          "The item list did not select the talisman");
    tap(tt::InputAction::Cancel);
    tap(tt::InputAction::West);
    check(menu.stage == tt::BattleMenuStage::Command && menu.command == tt::BattleCommandKind::Tactic,
          "Could not switch from items to tactics");
    tap(tt::InputAction::Confirm);
    check(menu.stage == tt::BattleMenuStage::List && menu.listIds == std::vector<unsigned>{ tactic },
          "The tactic list retained the item ID");
    tap(tt::InputAction::Confirm);
    check(menu.stage == tt::BattleMenuStage::Target && battle.targetMenuInitialized && menu.target == 4 &&
              inventory.snapshot() == stock,
          "Tactic targeting did not select Lu Qian or changed the bag");
}

void verifyBattleItemLastPage(const tt::Content& official, const tt::fs::path& output) {
    const tt::ResourceBundle resources(official);
    auto items = resources.json("items.json");
    auto& definitions = items.at("items");
    const auto medicine =
        std::find_if(definitions.begin(), definitions.end(), [](const auto& row) { return row.at("id") == 1u; });
    check(medicine != definitions.end(), "Missing battle medicine fixture");
    const auto use = medicine->at("use");
    unsigned extendedItems = 0;
    for(auto& item : definitions) {
        const auto id = item.at("id").get<unsigned>();
        if(id < 255 || id > 257) continue;
        item["type"] = "medicine";
        item["use"] = use;
        ++extendedItems;
    }
    check(extendedItems == 3, "Missing item identities around the byte boundary");
    const auto fixture =
        tt::test::sourceFixtureBundle(official.root, output / "test-output" / "item-last-page",
                                      { { "schema", 2 }, { "resources", { { "items.json", std::move(items) } } } });
    const tt::Content content(fixture);
    tt::Inventory inventory(content);
    const auto emptyBag = inventory.snapshot();
    tt::BattleSession session(content);
    const auto& battle = session.runtime();
    tt::PartyRoster party(battle.rules);
    party.recruit(1);
    auto hero = party.character(1);
    hero.hp = 1;
    party.replaceRecord(1, hero);
    tt::InterfaceView view(content);

    for(unsigned count = 249; count <= 254; ++count) {
        const unsigned lastSlot = count - 1;
        const unsigned id = 255 + (count - 249) % 3;
        auto stock = emptyBag;
        for(unsigned slot = 0; slot < count; ++slot)
            stock.at("bag").at(slot) = Json::array({ slot == lastSlot ? id : 1u, 2u });
        inventory.restore(stock);
        tt::BattlePrepared prepared;
        prepared.setup =
            battle.rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, prepared.random);
        for(unsigned slot = 1; slot < 8; ++slot) prepared.setup.clock.pause(slot);
        prepared.setup.clock.rates[0] = tt::CombatClock::fullGauge;
        prepared.setup.clock.markReady(0);
        prepared.menuMemory[0].command = 3;
        prepared.menuMemory[0].item = id;
        prepared.menuMemory[0].itemEntry = inventory.referenceAt(lastSlot);
        session.beginPrepared(party, prepared, &inventory);
        while(battle.phase == tt::BattlePhase::Opening) session.step();

        tt::BattleInteraction interaction(session);
        tt::InputTracker keyboard;
        const auto step = [&](tt::InputActions actions = {}) { interaction.step(keyboard.sample(actions), false); };
        const auto settle = [&] {
            for(unsigned frame = 0; frame < 180; ++frame) {
                step();
                if(!battle.menuPresentation.busy()) return;
            }
            throw std::runtime_error("Last-page panel transition did not finish");
        };
        const auto tap = [&](tt::InputAction key) {
            step();
            step(key);
            settle();
        };
        const auto& menu = interaction.state();
        const auto selectedLast = [&] {
            return menu.stage == tt::BattleMenuStage::List && menu.list.hasSelectedEntry() &&
                   menu.itemIndex == lastSlot && menu.listIds.at(lastSlot) == id &&
                   menu.listEntries.at(lastSlot).slot == lastSlot;
        };
        const auto openItemList = [&] {
            tap(tt::InputAction::Confirm);
            check(menu.stage == tt::BattleMenuStage::Command && menu.command == tt::BattleCommandKind::Item,
                  "Expected the remembered item command");
            tap(tt::InputAction::Confirm);
            check(menu.listIds.size() == count && selectedLast() && !battle.menuPresentation.arrows.down,
                  "Item menu did not reopen on its actual last page");
        };

        openItemList();
        auto background = battle.render();
        check(view.battle(tt::buildBattleHud(battle, menu), background).size() == 320 * 224,
              "Last item page could not render the full item identity");
        for(unsigned presses = 0; presses < 3; ++presses) tap(tt::InputAction::East);
        if(count % 2) {
            check(!menu.list.hasSelectedEntry() && menu.itemIndex == count, "Odd last page lost its empty position");
            tap(tt::InputAction::Confirm);
            check(menu.stage == tt::BattleMenuStage::List && inventory.snapshot() == stock,
                  "Empty last-page position confirmed an item");
            tap(tt::InputAction::West);
        }
        check(selectedLast(), "Right on the last page wrapped to a hidden item");
        tap(tt::InputAction::Confirm);
        check(menu.stage == tt::BattleMenuStage::Target, "Visible last item could not target");
        tap(tt::InputAction::Cancel);
        check(selectedLast() && inventory.snapshot() == stock && !battle.state.clock.queued(0),
              "Target cancellation consumed or retained a reservation");
        tap(tt::InputAction::Cancel);
        check(menu.stage == tt::BattleMenuStage::Command && inventory.snapshot() == stock,
              "Leaving the last page changed the bag");
        tap(tt::InputAction::Confirm);
        check(selectedLast(), "Reopening the list forgot the last item");
        tap(tt::InputAction::Confirm);
        step();
        step(tt::InputAction::Confirm);
        check(inventory.entryAt(0).quantity == 2 && inventory.entryAt(lastSlot).quantity == 1 &&
                  battle.menuMemory[0].item == id,
              "Final confirmation reserved the wrong stack or truncated its identity");

        if(count == 254) {
            session.reset();
            check(inventory.snapshot() == stock, "Interrupted menu close failed to refund the final stack");
            continue;
        }
        for(unsigned frame = 0; frame < 1000 && (battle.actionsCompleted != 1 || battle.readyAllies().empty()); ++frame)
            step();
        check(battle.actionsCompleted == 1 && !battle.readyAllies().empty() && battle.state.units[0].hp > 1,
              "Confirmed last item never settled or returned to the next turn");
        openItemList();
        check(inventory.entryAt(0).quantity == 2 && inventory.entryAt(lastSlot).quantity == 1,
              "Spending the last item changed the wrong stack");
        session.reset();
    }
}
}

// The battle fixture assembles the bag through a checkpoint, the party
// through the party domain and the fight through the battle domain.
std::unique_ptr<tt::WorldSession> prepare(
    const tt::Content& content, const tt::Json& input, bool controlled = true, bool authoredSkill = false,
    std::function<void(tt::PartyRoster&)> rosterSetup = [](tt::PartyRoster&) {},
    std::function<void(tt::BattlePrepared&)> battleSetup = [](tt::BattlePrepared&) {}, unsigned battleKind = 0) {
    auto checkpoint = tt::test::stableNewGameCheckpoint(content);
    checkpoint = tt::test::bagFixture(std::move(checkpoint), { { 0, 1, 1 },
                                                               { 1, 2, 2 },
                                                               { 2, 3, 3 },
                                                               { 3, 4, 4 },
                                                               { 4, 5, 5 },
                                                               { 5, 6, 6 },
                                                               { 6, 7, 7 },
                                                               { 7, 8, 8 },
                                                               { 253, 1, 99 } });
    auto world = tt::WorldSession::fromCheckpoint(content, std::move(checkpoint));
    auto party = world->party();
    for(unsigned id : { 2u, 3u, 8u }) party.recruit(id);
    if(!authoredSkill) {
        auto record = party.character(1);
        record.maxMp = std::max<uint64_t>(record.maxMp, 500);
        record.mp = record.maxMp;
        record.tactics = { 1, 4, 1, 4, 1, 4, 1, 4 };
        record.recoveryMeter = 33;
        party.replaceRecord(1, record);
    }
    rosterSetup(party);
    std::vector<tt::BattleParticipant> participants;
    const auto seats = input.at("formation").get<std::array<tt::CharacterId, 4>>();
    for(unsigned slot = 0; slot < seats.size(); ++slot)
        if(seats[slot]) participants.push_back({ party.character(seats[slot]), slot, party.isRear(seats[slot]) });
    tt::BattlePrepared prepared;
    prepared.setup = world->battle().rules.prepareBattle(512, tt::FormationBattle{ uint16_t(battleKind) }, participants,
                                                         prepared.random);
    prepared.menuMemory[0].command = input.at("memory_command");
    if(controlled) {
        for(unsigned slot = 0; slot < 8; ++slot) prepared.setup.clock.pause(slot);
        for(unsigned slot = 0; slot < 3; ++slot) prepared.setup.clock.markReady(slot);
    }
    battleSetup(prepared);
    world->commitParty(party.snapshot());
    world->beginPreparedBattle(prepared);
    world->chooseBattleDisplayMode(input.at("half_time").get<bool>() ? 1 : 0);
    world->drainAudio();
    return world;
}
int main(int argc, char** argv) {
    try {
        check(argc == 3 || argc == 4, "Expected content, isolated output and optional authored skill ID");
        tt::Content content(tt::fs::u8path(argv[1]));
        const auto output = tt::fs::u8path(argv[2]);
        tt::fs::create_directories(output);
        verifyWideEffectMotion();
        {
            // A zero interval or cycle count used to wrap through 256 frames per
            // cycle and leave palette-driven effects waiting indefinitely.
            const std::vector<uint32_t> colors{ 0 };
            for(const auto invalid :
                { std::array<uint8_t, 2>{ 0, 1 }, std::array<uint8_t, 2>{ 1, 0 }, std::array<uint8_t, 2>{ 0, 0 } }) {
                tt::PaletteFade fade;
                bool rejected = false;
                try {
                    fade.begin(0, colors, invalid[0], invalid[1]);
                } catch(const std::runtime_error&) { rejected = true; }
                check(rejected && !fade.active(), "Palette fade accepted a zero interval or cycle count");
            }
            tt::PaletteFade fade;
            tt::Palette palette{};
            fade.begin(0, colors, 2, 3);
            for(unsigned frame = 0; frame < 5; ++frame) fade.step(palette);
            check(fade.active(), "Positive palette fade ended before its declared cycles");
            fade.step(palette);
            check(!fade.active(), "Positive palette fade did not end after interval times cycles");
        }
        {
            // Optional timing is defaulted once at the catalog boundary; authored
            // summon values remain explicit and reach the renderer unchanged.
            const auto art = content.battleArtCatalog();
            const auto* omitted = art->skillEffect(1);
            check(omitted && omitted->restoreDelay == 3 && omitted->restoreCycles == 3 && !omitted->hasRestoreCycles,
                  "Omitted palette restore timing did not decode to the default");
            for(const auto& expected : { std::array<unsigned, 3>{ 65, 3, 3 }, std::array<unsigned, 3>{ 66, 3, 5 },
                                         std::array<unsigned, 3>{ 67, 3, 3 }, std::array<unsigned, 3>{ 69, 5, 3 },
                                         std::array<unsigned, 3>{ 74, 3, 2 } }) {
                const auto* effect = art->skillEffect(expected[0]);
                check(effect && effect->restoreDelay == expected[1] && effect->restoreCycles == expected[2] &&
                          effect->hasRestoreCycles,
                      "Authored summon palette restore timing did not decode");
            }
            const auto* centered = art->skillEffect(20);
            check(centered && centered->hasRestoreCycles && centered->restoreCycles == 5,
                  "Centered sigils lost their required restore cycle count");
        }
        std::unique_ptr<tt::WorldSession> world;
        unsigned scenarios = 0, renders = 0;
        const auto settle = [&] {
            for(unsigned frame = 0; frame < 180; ++frame) {
                world->step(tt::InputActions{});
                if(!world->battle().menuPresentation.busy()) return;
            }
            throw std::runtime_error("Battle panel transition did not finish");
        };
        const auto tap = [&](tt::InputAction button) {
            world->step(tt::InputActions{});
            world->step(button);
            settle();
        };
        if(argc == 4) {
            const unsigned id = unsigned(std::stoul(argv[3]));
            const tt::Json input = { { "formation", { 1, 2, 3, 0 } }, { "memory_command", 2 }, { "half_time", false } };
            world = prepare(content, input, true, true);
            const auto& battle = world->battle();
            const auto& skill = battle.rules.skill(id);
            const auto hp = battle.state.units[0].hp, mp = battle.state.units[0].mp;
            check(id == skill.id && skill.operation == tt::SkillOperation::Heal && skill.visual != id,
                  "Expected an authored skill with a reused healing visual");
            settle();
            tap(tt::InputAction::Confirm);
            tap(tt::InputAction::Confirm);
            check(world->battleMenu().listIds == std::vector<unsigned>{ id },
                  "Authored skill missing from the real tactics menu");
            tap(tt::InputAction::Confirm);
            check(world->battleMenu().target == 0, "Authored healing skill could not target the caster");
            tap(tt::InputAction::Confirm);
            for(unsigned frame = 0; frame < 2400 && battle.actionsCompleted == 0; ++frame)
                world->step(tt::InputActions{});
            check(battle.actionsCompleted == 1 && battle.state.units[0].hp > hp &&
                      battle.state.units[0].mp == mp - skill.mpCost,
                  "Authored skill did not spend MP and resolve healing");
            std::cout << "PASS authored skill " << id << " menu, MP cost, reused visual and health settlement\n";
            return 0;
        }
        verifyItemToTacticSwitch(content);
        verifyBattleItemLastPage(content, output);
        verifyWideInspectionNumbers(content);
        verifyWideTacticCosts(content, output);
        // Constructed input fixtures cover command, skill and item menus in both
        // clock modes. Old state/pixel snapshots are not architecture acceptance.
        for(bool halfTime : { false, true })
            for(unsigned memory : { 0u, 2u, 3u }) {
                const tt::Json input = { { "formation", { 1, 2, 3, 0 } },
                                         { "memory_command", memory },
                                         { "half_time", halfTime } };
                world = prepare(content, input);
                check(world->battle().view.attackSound(world->battle().state, 0) == tt::SoundCommand{ 167 },
                      "Party attack sound did not resolve to the compiled PSG command");
                check(world->battle().menuPresentation.panel == tt::BattlePanel::Enemy &&
                          !world->battle().menuPresentation.busy(),
                      "Battle began without a stable enemy panel");
                const auto firstMenu = world->render();
                check(firstMenu.size() == 320 * 224, "First battle menu frame could not render");
                ++renders;
                settle();
                const auto permanent = world->party().encode();
                const auto inventory = observe(*world).at("inventory");
                const auto mp = world->battle().state.units[0].mp;
                tap(tt::InputAction::Confirm);
                check(world->battleMenu().stage == tt::BattleMenuStage::Command, "Confirm did not open command menu");
                check(world->render() != firstMenu, "Opening the command panel left the first menu frame unchanged");
                ++renders;
                settle();
                const auto& marker = world->battle().menuPresentation.readyMarker;
                check(marker.visible && marker.actor == 0, "Ready marker state was not published");
                tt::InterfaceView interface(content);
                const auto hud = tt::buildBattleHud(world->battle(), world->battleMenu());
                const auto background = world->battle().render();
                auto markerBuffer = background;
                const auto withMarker = interface.battle(hud, markerBuffer, true);
                auto hiddenHud = hud;
                hiddenHud.menu.readyMarker.visible = false;
                auto hiddenBuffer = background;
                const auto withoutMarker = interface.battle(hiddenHud, hiddenBuffer, true);
                const int markerX = hud.unitX[marker.actor] + 8;
                const int markerY = hud.unitY[marker.actor] - 7;
                check(markerX >= 0 && markerY >= 0 && markerX + 16 <= 256 && markerY + 8 <= 224,
                      "Ready marker anchor left the battle viewport");
                unsigned markerPixels = 0;
                for(int y = markerY; y < markerY + 8; ++y)
                    for(int x = markerX; x < markerX + 16; ++x) {
                        const auto at = size_t(y) * 320 + size_t(x + 32);
                        markerPixels += withMarker.at(at) != withoutMarker.at(at);
                    }
                check(markerPixels > 20, "Ready marker did not draw above the acting ally");
                const auto command = tt::battleCommandGrid[memory];
                check(world->battleMenu().command == command, "Command memory selected wrong action");
                tap(tt::InputAction::Confirm);
                if(command != tt::BattleCommandKind::Attack) {
                    check(world->battleMenu().stage == tt::BattleMenuStage::List &&
                              !world->battleMenu().listIds.empty(),
                          "Skill/item list did not open");
                    check(world->battle().menuPresentation.listTextReady && world->render().size() == 320 * 224,
                          "Interaction did not publish a renderable list");
                    ++renders;
                    const auto& menu = world->battleMenu();
                    check(menu.listIds.size() == menu.listValues.size(), "List quantities/costs lost their entries");
                    if(command == tt::BattleCommandKind::Item) {
                        check(menu.listEntries.size() == menu.listIds.size(), "Item list lost inventory references");
                        check(menu.listEntries.back().slot == 253, "Sparse inventory entry was dropped");
                    }
                    tap(tt::InputAction::Confirm);
                    check(world->battleMenu().stage == tt::BattleMenuStage::Target,
                          "List confirm did not select a target");
                    check(world->battleMenu().target < 4, "Recovery action did not target allies");
                    tap(tt::InputAction::Cancel);
                    check(world->battleMenu().stage == tt::BattleMenuStage::List,
                          "Target cancel did not return to list");
                    tap(tt::InputAction::Cancel);
                    check(world->battleMenu().stage == tt::BattleMenuStage::Command,
                          "List cancel did not return to commands");
                } else {
                    check(world->battleMenu().stage == tt::BattleMenuStage::Target && world->battleMenu().target >= 4,
                          "Attack did not target an opponent");
                    tap(tt::InputAction::Cancel);
                    check(world->battleMenu().stage == tt::BattleMenuStage::Command,
                          "Attack target cancel did not return to commands");
                }
                tap(tt::InputAction::Cancel);
                check(world->battleMenu().stage == tt::BattleMenuStage::Ready,
                      "Command cancel did not return to ready actors");
                check(world->party().encode() == permanent, "Menu changed permanent records before settlement");
                check(observe(*world).at("inventory") == inventory, "Cancelled menu consumed inventory");
                check(world->battle().state.units[0].mp == mp, "Cancelled menu consumed MP");
                check(world->battle().state.clock.halfTime == halfTime, "Menu lost selected clock mode");
                const auto image = world->render();
                check(image.size() == 320 * 224, "Battle menu surface dimensions changed");
                ++renders;
                ++scenarios;
            }
        for(unsigned restriction : { 0u, 1u, 2u }) {
            const tt::Json input = { { "formation", { 1, 2, 3, 0 } }, { "memory_command", 2 }, { "half_time", false } };
            world = prepare(
                content, input, true, false,
                [&](tt::PartyRoster& roster) {
                    auto record = roster.character(1);
                    record.tactics.fill(1);
                    if(restriction == 1) record.mp = 0;
                    roster.replaceRecord(1, record);
                },
                [restriction](tt::BattlePrepared& prepared) {
                    if(restriction == 2) prepared.setup.units[0].ailment.apply(tt::CombatStatus::Silence, 3, 0);
                });
            const auto& runtime = world->battle();
            settle();
            tap(tt::InputAction::Confirm);
            const bool expected = restriction == 0;
            const auto options = runtime.availableCommands(0);
            check(options.allows(tt::BattleCommandKind::Tactic) == expected && (!options.tactics.empty()) == expected,
                  "Incorrect tactic availability in the domain");
            check((world->battleMenu().command == tt::BattleCommandKind::Tactic) == expected,
                  "Command menu selected an unavailable tactic or skipped an available one");
            if(expected) {
                tap(tt::InputAction::Confirm);
                check(world->battleMenu().stage == tt::BattleMenuStage::List && !world->battleMenu().listIds.empty() &&
                          world->battleMenu().listIds.front() == 1,
                      "Available tactic did not enter the actual list");
            }
            check(world->battleCommand({ 0, tt::BattleSkill{ tt::BattleSkillKind::Tactic, 1, 0 } }) == expected,
                  "Menu tactic availability disagrees with command submission");
        }
        {
            const tt::Json input = { { "formation", { 1, 2, 3, 0 } },
                                     { "memory_command", tt::battleCommandGridIndex(tt::BattleCommandKind::Guard) },
                                     { "half_time", false } };
            world = prepare(content, input);
            settle();
            tap(tt::InputAction::Confirm);
            check(world->battleMenu().command == tt::BattleCommandKind::Guard, "Guard did not open on its menu cell");
            tap(tt::InputAction::Confirm);
            for(unsigned frame = 0; frame < 60 && !world->battle().state.units[0].guarding; ++frame)
                world->step(tt::InputActions{});
            check(world->battle().state.units[0].guarding, "Guard did not execute through the menu");
        }
        for(unsigned skill : { 13u, 4u }) {
            const tt::Json input = { { "formation", { 1, 2, 3, 0 } }, { "memory_command", 2 }, { "half_time", false } };
            world = prepare(
                content, input, true, false,
                [&](tt::PartyRoster& roster) {
                    for(const unsigned id : { 1u, 2u }) {
                        auto record = roster.character(id);
                        record.hp = 1;
                        roster.replaceRecord(id, record);
                    }
                    auto down = roster.character(3);
                    down.hp = 0;
                    roster.replaceRecord(3, down);
                    auto caster = roster.character(1);
                    caster.tactics.fill(uint8_t(skill));
                    roster.replaceRecord(1, caster);
                },
                [](tt::BattlePrepared& prepared) {
                    prepared.setup.units[2].knockOut();
                    prepared.setup.clock.remove(2);
                });
            const auto& battle = world->battle();
            const auto policy = battle.rules.skillTargetPolicy(skill);
            const auto expected = skill == 13 ? std::vector<unsigned>{ 2 } : std::vector<unsigned>{ 0, 1 };
            check(policy.candidates(battle.state, 0) == expected,
                  "Living/group and revival target candidates overlapped");
            settle();
            tap(tt::InputAction::Confirm);
            tap(tt::InputAction::Confirm);
            check(world->battleMenu().stage == tt::BattleMenuStage::List,
                  ("Target fixture could not open the tactic list; stage=" +
                   std::to_string(unsigned(world->battleMenu().stage)) +
                   ", command=" + std::to_string(unsigned(world->battleMenu().command)) +
                   ", tactics=" + std::to_string(battle.availableCommands(0).tactics.size()) +
                   ", actor=" + std::to_string(world->battleMenu().actor) +
                   ", memory=" + std::to_string(battle.menuMemory[world->battleMenu().actor].command) +
                   ", skill=" + std::to_string(battle.state.party[world->battleMenu().actor].tactics.front()))
                      .c_str());
            tap(tt::InputAction::Confirm);
            if(skill == 13) {
                check(world->battleMenu().stage == tt::BattleMenuStage::Target && world->battleMenu().target == 2,
                      "Revival did not select the down ally");
                tap(tt::InputAction::Confirm);
            }
            for(unsigned frame = 0; frame < 2400 && battle.actionsCompleted == 0; ++frame)
                world->step(tt::InputActions{});
            check(battle.actionsCompleted == 1, "Targeted skill did not execute");
            if(skill == 13)
                check(!battle.state.units[2].down() && battle.state.units[2].hp > 0 && battle.state.units[1].hp == 1,
                      "Revive changed the wrong unit");
            else
                check(battle.state.units[0].hp > 1 && battle.state.units[1].hp > 1 && battle.state.units[2].down(),
                      "Group healing did not respect the eligible ally set");
        }
        {
            const tt::Json input = { { "formation", { 1, 2, 3, 0 } }, { "memory_command", 0 }, { "half_time", false } };
            world = prepare(
                content, input, true, false, [](tt::PartyRoster&) {},
                [](tt::BattlePrepared& prepared) {
                    prepared.setup.units[4].depart();
                    prepared.setup.clock.remove(4);
                    prepared.menuMemory[0].targetSlot = 4;
                });
            const auto& battle = world->battle();
            check(battle.state.clock.enemyCount >= 2, "Stale target fixture needs two enemies");
            settle();
            tap(tt::InputAction::Confirm);
            constexpr unsigned departed = 4;
            check(!world->battleCommand({ 0, tt::BattleAttack{ departed } }), "Command confirmed a departed target");
            tap(tt::InputAction::Confirm);
            check(world->battleMenu().stage == tt::BattleMenuStage::Target && world->battleMenu().target != departed &&
                      !battle.state.clock.queued(0),
                  ("Stale confirmation did not move the cursor without committing; stage=" +
                   std::to_string(unsigned(world->battleMenu().stage)) +
                   ", target=" + std::to_string(world->battleMenu().target) +
                   ", queued=" + std::to_string(battle.state.clock.queued(0)))
                      .c_str());
            tap(tt::InputAction::Confirm);
            check(battle.state.clock.queued(0), "Replacement target could not be confirmed");
        }
        for(bool interrupt : { false, true }) {
            // Fixture injuries and status isolate the renderer. A real group-heal
            // command produces both popups on the same simulation frame.
            constexpr unsigned statusSlot = 2;
            const tt::Json input = { { "formation", { 1, 2, 3, 0 } }, { "memory_command", 2 }, { "half_time", false } };
            world = prepare(
                content, input, true, false,
                [&](tt::PartyRoster& roster) {
                    for(const unsigned id : { 1u, 2u }) {
                        auto record = roster.character(id);
                        record.hp = 1;
                        roster.replaceRecord(id, record);
                    }
                    auto caster = roster.character(1);
                    caster.tactics.fill(4);
                    roster.replaceRecord(1, caster);
                },
                [statusSlot](tt::BattlePrepared& prepared) {
                    prepared.setup.units[statusSlot].ailment.apply(tt::CombatStatus::Poison, 20, 535);
                });
            const auto& battle = world->battle();
            const auto& status = battle.state.units[statusSlot].ailment;
            check(world->battleCommand({ 0, tt::BattleSkill{ tt::BattleSkillKind::Tactic, 4, 0 } }),
                  "Overlay fixture command rejected");
            unsigned overlap = 0;
            for(unsigned frame = 0; frame < 2400 && !battle.actionsCompleted; ++frame) {
                world->step(tt::InputActions{});
                if(!battle.view.popupKind(0) || !battle.view.popupKind(1)) continue;
                const auto image = world->render();
                auto withoutStatusState = battle.state;
                withoutStatusState.units[statusSlot].ailment.clear();
                const auto withoutStatus = battle.view.render(withoutStatusState);
                check(withoutStatus != image, "Status icon was invisible during both popups");
                if(interrupt) {
                    auto previousBattle = battle.state;
                    world->newGame();
                    check(!world->battling() && !battle.view.popupKind(0) && !battle.view.popupKind(1),
                          "New game retained interrupted battle popups");
                    const auto ended = battle.view.render(previousBattle);
                    previousBattle.units[statusSlot].ailment.clear();
                    check(ended == battle.view.render(previousBattle), "New game retained an interrupted status icon");
                    break;
                }
                if(overlap == 0 || overlap == 8 || overlap == 16 || overlap == 24)
                    tt::test::writePpm(output / ("battle-overlays-" + std::to_string(overlap) + ".ppm"), image);
                ++overlap;
            }
            if(interrupt) {
                check(!world->battling(), "Interrupted overlay case never reached concurrent effects");
                continue;
            }
            check(overlap >= 25 && battle.actionsCompleted == 1,
                  "Concurrent battle overlays did not complete through the real heal command");
            check(!battle.view.popupKind(0) && !battle.view.popupKind(1) && status.present(),
                  "Completed popups changed the independent status duration");
        }
        for(unsigned skill : { 1u, 4u, 71u })
            for(bool cancel : { false, true }) {
                // Exercise one single-target, one all-target and one summon animation
                // through the normal command and presentation scheduler.
                const tt::Json input = { { "formation", { 1, 2, 3, 0 } },
                                         { "memory_command", 2 },
                                         { "half_time", false } };
                world = prepare(
                    content, input, true, false,
                    [&](tt::PartyRoster& roster) {
                        for(const unsigned id : { 1u, 2u }) {
                            auto record = roster.character(id);
                            record.hp = 1;
                            roster.replaceRecord(id, record);
                        }
                        auto caster = roster.character(1);
                        caster.tactics.fill(uint8_t(skill));
                        roster.replaceRecord(1, caster);
                    },
                    [](tt::BattlePrepared&) {});
                const auto& battle = world->battle();
                const auto targets = battle.rules.skillTargetPolicy(skill).candidates(battle.state, 0);
                check(!targets.empty() && world->battleCommand({ 0, tt::BattleSkill{ tt::BattleSkillKind::Tactic, skill,
                                                                                     targets.front() } }),
                      "Skill effect fixture command rejected");
                unsigned activeFrames = 0, summonFrames = 0, total = 0;
                tt::Json trace = tt::Json::array();
                tt::Palette palette{};
                std::array<int, 8> offsetX{}, offsetY{};
                std::vector<uint8_t> atlas;
                bool cancelled = false;
                for(; total < 3000 && !battle.actionsCompleted; ++total) {
                    if(cancel && !activeFrames && !summonFrames) {
                        palette = battle.view.colors();
                        atlas = battle.view.tileAtlas();
                        offsetX = battle.view.actorOffsetX();
                        offsetY = battle.view.actorOffsetY();
                    }
                    world->step(tt::InputActions{});
                    const bool prelude = battle.view.summonPreludeActive();
                    const bool effect = bool(battle.view.activeSkillEffect());
                    if(prelude) ++summonFrames;
                    if(effect) ++activeFrames;
                    if(cancel && activeFrames + summonFrames == 24) {
                        world->newGame();
                        check(!world->battling() && !battle.view.activeSkillEffect() &&
                                  !battle.view.summonPreludeActive() &&
                                  battle.view.feedback(tt::BattleCue::EffectsComplete, battle.state, 0) ==
                                      tt::BattleFeedback::Reached,
                              "Interrupted battle retained a skill playback");
                        check(battle.view.colors() == palette && battle.view.tileAtlas() == atlas &&
                                  battle.view.actorOffsetX() == offsetX && battle.view.actorOffsetY() == offsetY &&
                                  battle.view.windowPosition() == 144,
                              "Cancelled effect retained palette, atlas or displacement");
                        cancelled = true;
                        break;
                    }
                    if((prelude || effect) && (summonFrames + activeFrames) % 23 == 1)
                        trace.push_back({ total, prelude, effect, tt::test::pixelCrc(world->render()) });
                }
                if(cancel) {
                    check(cancelled, "Cancellation fixture never reached an active effect");
                    continue;
                }
                check(activeFrames && battle.actionsCompleted == 1, "Skill effect did not complete");
                check(bool(summonFrames) == (skill == 71) && !battle.view.activeSkillEffect() &&
                          !battle.view.summonPreludeActive(),
                      "Skill effect left its presentation active");
                std::ofstream capture(output / ("skill-effect-" + std::to_string(skill) + ".json"));
                capture << tt::Json{
                    { "active", activeFrames }, { "summon", summonFrames }, { "steps", total }, { "frames", trace }
                }.dump(2);
                check(bool(capture), "Failed to record the representative skill effect");
            }
        for(unsigned skill : { 65u, 66u, 67u, 69u, 74u }) {
            // The five expensive summon effects must restore their palette and
            // settle through the real command/presentation scheduler.
            const tt::Json input = { { "formation", { 1, 2, 3, 0 } }, { "memory_command", 2 }, { "half_time", false } };
            world = prepare(
                content, input, true, false,
                [&](tt::PartyRoster& roster) {
                    auto caster = roster.character(1);
                    caster.tactics.fill(uint8_t(skill));
                    roster.replaceRecord(1, caster);
                },
                [](tt::BattlePrepared&) {});
            const auto& battle = world->battle();
            const auto targets = battle.rules.skillTargetPolicy(skill).candidates(battle.state, 0);
            check(!targets.empty() && world->battleCommand({ 0, tt::BattleSkill{ tt::BattleSkillKind::Tactic, skill,
                                                                                 targets.front() } }),
                  "Summon effect fixture command rejected");
            constexpr unsigned frameLimit = 800;
            unsigned preludeFrames = 0, effectFrames = 0, total = 0;
            for(; total < frameLimit && !battle.actionsCompleted; ++total) {
                world->step(tt::InputActions{});
                if(battle.view.summonPreludeActive()) ++preludeFrames;
                if(battle.view.activeSkillEffect()) ++effectFrames;
            }
            check(battle.actionsCompleted == 1, "Summon effect did not complete: " + std::to_string(skill));
            check(total < frameLimit, "Summon effect exceeded its frame budget: " + std::to_string(skill));
            check(preludeFrames && effectFrames && !battle.view.activeSkillEffect() &&
                      !battle.view.summonPreludeActive(),
                  "Summon effect left its presentation active: " + std::to_string(skill));
            std::cout << "PASS summon skill " << skill << " prelude=" << preludeFrames << " effect=" << effectFrames
                      << " total=" << total << "\n";
        }
        {
            // 龙王's red hemisphere is solid on the normal half of the battle window
            // flash; the other half is a full white field, not a transparent dome.
            const tt::Json input = { { "formation", { 1, 2, 3, 0 } }, { "memory_command", 2 }, { "half_time", false } };
            world = prepare(
                content, input, true, false,
                [](tt::PartyRoster& roster) {
                    auto caster = roster.character(1);
                    caster.tactics.fill(65);
                    roster.replaceRecord(1, caster);
                },
                [](tt::BattlePrepared&) {});
            const auto& battle = world->battle();
            const auto targets = battle.rules.skillTargetPolicy(65).candidates(battle.state, 0);
            check(!targets.empty() &&
                      world->battleCommand({ 0, tt::BattleSkill{ tt::BattleSkillKind::Tactic, 65, targets.front() } }),
                  "Summon scene fixture command rejected");
            bool sawDome = false, sawBlink = false;
            unsigned blinkRed = 0, blinkWhite = 0;
            for(unsigned step = 0; step < 3000 && !battle.actionsCompleted; ++step) {
                world->step(tt::InputActions{});
                if(!battle.view.activeSkillEffect()) continue;
                const bool windowOpen = battle.view.windowPosition() != 0;
                const auto image = world->render();
                unsigned red = 0, white = 0;
                for(unsigned y = 0; y < 144; ++y)
                    for(unsigned x = 32; x < 288; ++x) {
                        const auto pixel = image[y * 320 + x];
                        const auto r = (pixel >> 16) & 255, g = (pixel >> 8) & 255, b = pixel & 255;
                        if(r > 180 && g < 40 && b < 40) ++red;
                        if(pixel == 0xffffff) ++white;
                    }
                if(windowOpen && red > 3000) {
                    sawDome = true;
                } else if(sawDome && !windowOpen) {
                    sawBlink = true;
                    blinkRed = red;
                    blinkWhite = white;
                    break;
                }
            }
            check(sawDome && sawBlink, "Summon scene did not alternate its foreground window");
            check(blinkRed < 1500, "Window blink kept the solid summon dome visible");
            check(blinkWhite > 144 * 256 / 2, "Window blink did not show the original white field");
        }
        // Normal clocks and opponents: commands enter through held confirm only.
        // This is an isolated battle fixture, not a route or injected progress.
        const tt::Json input = { { "formation", { 1, 2, 3, 0 } }, { "memory_command", 0 }, { "half_time", false } };
        world = prepare(content, input, false);
        const auto formation = world->party().snapshot().formation;
        for(unsigned frame = 0; frame < 20000 && world->battling(); ++frame) world->step(tt::InputAction::Confirm);
        check(!world->battling() && world->battle().outcome == tt::BattlePhase::Victory,
              "Held-confirm battle did not win/return normally");
        check(world->party().snapshot().formation == formation, "Button-driven battle changed formal formation");
        world->newGame();
        check(world->battleMenu().stage == tt::BattleMenuStage::Ready && world->battleMenu().listIds.empty(),
              "New game retained battle menu");
        {
            // Character hit art is true colour: every custom impact frame must render
            // its authored palette entries instead of a black silhouette.
            struct HitExpectation {
                unsigned id;
                std::vector<uint32_t> colors;
            };
            const std::vector<HitExpectation> expectations{
                { 1, { 0xffff24, 0xff9224, 0xff0000, 0xb60000 } }, { 2, { 0xffff24, 0xff9224, 0xff0000, 0xb60000 } },
                { 3, { 0xffffff, 0xb6b6b6, 0x246dff, 0x0024b6 } }, { 4, { 0xffffff, 0xb6b6b6, 0x246dff, 0x0024b6 } },
                { 5, { 0xffff24, 0xff9224, 0xff0000, 0xb60000 } }, { 6, { 0xffffff, 0xb6b6b6, 0x246dff, 0x0024b6 } },
                { 7, { 0xffff24, 0xff9224, 0xff0000, 0xb60000 } }, { 8, { 0xffffff, 0xff9224, 0x00246d } },
            };
            for(const auto& expectation : expectations) {
                const tt::Json hitInput = { { "formation", { expectation.id, 0, 0, 0 } },
                                            { "memory_command", 0 },
                                            { "half_time", false } };
                world = prepare(content, hitInput, true, false, [](tt::PartyRoster& roster) {
                    for(const unsigned id : { 4u, 5u, 6u, 7u }) roster.recruit(id);
                });
                const auto setup = world->battle().state;
                tt::BattleView plainView(content);
                plainView.begin(setup);
                const auto plain = plainView.render(setup);
                tt::BattleView hitView(content);
                hitView.begin(setup);
                hitView.attackImpact(setup, 0, 4);
                const auto hit = hitView.render(setup);
                std::set<uint32_t> changed;
                for(size_t index = 0; index < plain.size(); ++index)
                    if(plain[index] != hit[index]) changed.insert(hit[index] & 0xffffff);
                check(!changed.empty(), "Character hit effect produced no visible pixels for character " +
                                            std::to_string(expectation.id));
                check(!changed.count(0),
                      "Character hit effect rendered black pixels for character " + std::to_string(expectation.id));
                for(const uint32_t color : expectation.colors)
                    check(changed.count(color), "Character hit effect lost colour " + std::to_string(color) +
                                                    " for character " + std::to_string(expectation.id));
            }
        }
        {
            // VFX-01 non-blocking rendering primitives: staggered dual popups, afterimages,
            // 0..144 shake (HUD untouched), bounded target flash, transient VFX, status icons & enemy short flash.
            const tt::Json vfxInput = { { "formation", { 1, 2, 3, 0 } },
                                        { "memory_command", 0 },
                                        { "half_time", false } };
            world = prepare(content, vfxInput, true);
            auto setup = world->battle().state;
            tt::BattleView vfxView(content);
            vfxView.begin(setup);
            vfxView.popup(setup, 4, 100, 2);
            const int primaryBaseY = vfxView.activePopups(4).front().y;
            vfxView.staggeredPopup(setup, 4, 25, 2, 9, 6, 0);
            for(unsigned f = 0; f < 8; ++f) vfxView.step(setup);
            check(vfxView.activePopups(4).size() == 1, "Staggered second popup appeared too early");
            vfxView.step(setup);
            check(vfxView.activePopups(4).size() == 2,
                  "Staggered second popup did not appear concurrently after delay");
            check(vfxView.activePopups(4)[0].amount == 100 && vfxView.activePopups(4)[1].amount == 25,
                  "Concurrent dual popup amounts mismatched");
            check(vfxView.activePopups(4)[1].y == primaryBaseY,
                  "Second dual popup should land on the same bottom row as primary");

            // Non-blocking VFX must not block BattleCue::EffectsComplete.
            vfxView.startAfterimage(0, 3, 2, { 178, 122, 71 }, 6, { 140, 190, 235 });
            vfxView.triggerBattleShake(3, 6);
            vfxView.triggerTargetFlash(4, 4, 0xffffff, 180);
            vfxView.spawnTransientVfx(
                { tt::TransientVfxSpec::Kind::StarSpark, 160, 180, 180, 0, 7, 0xffffff, 0xffff6d });
            vfxView.showEnemyTraitNotice("会心一击", 22);
            vfxView.step(setup);
            check(vfxView.hasAfterimage(0) && vfxView.battleShakeOffsetY() != 0 && vfxView.hasTargetFlash(4) &&
                      vfxView.transientVfxCount() == 1 && vfxView.activeEnemyTraitNotice() == "会心一击",
                  "Non-blocking VFX state was not activated");
            // Verify shake only moves battle viewport 0..144 and leaves HUD 144..224 untouched.
            const auto shaken = vfxView.render(setup);
            auto plainView = std::make_unique<tt::BattleView>(content);
            plainView->begin(setup);
            const auto unshaken = plainView->render(setup);
            check(std::equal(unshaken.begin() + 144 * 320, unshaken.end(), shaken.begin() + 144 * 320),
                  "Battlefield shake displaced the HUD rows >= 144");
            check(!std::equal(unshaken.begin(), unshaken.begin() + 144 * 320, shaken.begin()),
                  "Non-blocking VFX produced no visual change in battle viewport 0..144");
            // Verify sealed() + tacticMark() render side-by-side status icons on target.
            setup.traitsFor(4).applySeal(true, 1, 3);
            setup.traitsFor(0).markOpponent(4, 20);
            const auto withTraitIcons = plainView->render(setup);
            check(withTraitIcons != unshaken, "Side-by-side trait status icons (seal/mark) did not render");
            // Let primary popup finish (~45 frames) while enemy notice/afterimage expire automatically.
            for(unsigned f = 0; f < 50; ++f) vfxView.step(setup);
            check(vfxView.feedback(tt::BattleCue::EffectsComplete, setup, 0) == tt::BattleFeedback::Reached,
                  "Non-blocking VFX blocked BattleCue::EffectsComplete");
            check(!vfxView.activeEnemyTraitNotice().has_value(), "Enemy trait notice did not auto-expire");
        }
        {
            // Large Boss models and damage numbers share the same screen space. The
            // number must sort in front of its target without changing its float start.
            const tt::Json bossInput = { { "formation", { 1, 2, 3, 0 } },
                                         { "memory_command", 0 },
                                         { "half_time", false } };
            for(const unsigned kind : { 76u, 77u, 78u }) {
                world =
                    prepare(content, bossInput, true, false, [](tt::PartyRoster&) {}, [](tt::BattlePrepared&) {}, kind);
                const auto logical = world->render();
                const auto window = world->render(true);
                check(logical.size() == 320 * 224, "Logical battle resolution changed");
                if(kind == 78) {
                    check(window == logical, "Unscaled boss changed at window resolution");
                    continue;
                }
                check(window.size() == 1280 * 896, "Scaled boss lost window detail");
                bool subpixelEdge = false;
                for(unsigned y = 0; y < 144 * 4; ++y)
                    for(unsigned x = 32 * 4; x < 180 * 4; ++x)
                        if(x % 4 && window[y * 1280 + x] != window[y * 1280 + x - 1]) subpixelEdge = true;
                check(subpixelEdge, "Boss was downsampled before window presentation");
                for(unsigned y = 144; y < 224; ++y)
                    for(unsigned x = 0; x < 320; ++x)
                        check(window[y * 4 * 1280 + x * 4] == logical[y * 320 + x], "Scaled battle HUD changed");
            }
            for(const unsigned kind : { 77u, 79u }) {
                world =
                    prepare(content, bossInput, true, false, [](tt::PartyRoster&) {}, [](tt::BattlePrepared&) {}, kind);
                const auto& battle = world->battle();
                const auto setup = battle.state;
                tt::BattleView bossView(content);
                bossView.begin(setup);
                bossView.popup(setup, 4, 4321, 2);
                const auto popups = bossView.activePopups(4);
                const auto bounds = bossView.unitBounds(setup, 4);
                check(popups.size() == 1, "Boss damage popup did not reveal for battle " + std::to_string(kind));
                check(popups.front().depth > bounds[1] + bounds[3],
                      "Boss damage popup was not layered in front of its model for battle " + std::to_string(kind));
                check(popups.front().y == bounds[1] + ((bounds[3] + 1) & 255) - 9,
                      "Boss damage popup float origin changed for battle " + std::to_string(kind));
            }
        }
        {
            // Grudge counter (trait 115) while enemy ATB becomes ready must not overwrite the derived action.
            const tt::Json grudgeInput = { { "formation", { 1, 2, 3, 0 } },
                                           { "memory_command", 0 },
                                           { "half_time", false } };
            world = prepare(
                content, grudgeInput, false, false,
                [](tt::PartyRoster& roster) {
                    for(const unsigned id : { 1u, 2u, 3u }) roster.replaceRecord(id, roster.characterAtLevel(id, 20));
                },
                [](tt::BattlePrepared& prepared) {
                    prepared.setup.kind = 10;
                    prepared.setup.clock.enemyCount = 1;
                    prepared.setup.units[4].enemyId = 24; // Yuan Shu (binds Grudge trait 115)
                    prepared.setup.units[4].hp = 900;
                    prepared.setup.units[4].maxHp = 900;
                    prepared.setup.units[4].mp = 200;
                    prepared.setup.clock.rates[4] = tt::CombatClock::fullGauge;
                    prepared.setup.clock.meters[4] = 32;
                    for(unsigned s = 5; s < 8; ++s) {
                        prepared.setup.units[s].depart();
                        prepared.setup.clock.remove(s);
                    }
                });
            const auto& battle = world->battle();
            for(unsigned frame = 0; frame < 1500 && world->battling(); ++frame) {
                for(const auto actor : battle.readyAllies())
                    if(const auto target = battle.preferredTarget(actor, {}))
                        world->battleCommand({ actor, tt::BattleAttack{ *target } });
                world->step(tt::InputActions{});
            }
            check(battle.actionsCompleted > 0, "Grudge counter ATB-ready scenario did not execute actions");
        }
        {
            // Mid-battle switch command menu navigation, reserve list rendering, and execution.
            tt::BattleSession session(content);
            const auto& battle = session.runtime();
            tt::PartyRoster party(battle.rules);
            for(const unsigned id : { 1u, 2u, 3u, 4u, 5u }) {
                party.recruit(id);
                party.replaceRecord(id, party.characterAtLevel(id, 15));
            }
            tt::BattlePrepared prepared;
            std::vector<tt::BattleParticipant> active;
            for(unsigned slot = 0; slot < 4; ++slot) active.push_back({ party.character(slot + 1), slot, false });
            prepared.setup = battle.rules.prepareBattle(512, tt::FormationBattle{ 0 }, active, prepared.random);
            for(unsigned slot = 0; slot < 8; ++slot) prepared.setup.clock.pause(slot);
            prepared.setup.clock.meters[0] = tt::CombatClock::fullMeter;
            prepared.setup.clock.markReady(0);
            session.beginPrepared(party, prepared);
            for(unsigned frame = 0; frame < 400 && battle.phase == tt::BattlePhase::Opening; ++frame) session.step();
            check(battle.phase == tt::BattlePhase::Running, "Switch UI fixture did not finish opening");

            tt::BattleInteraction interaction(session);
            const tt::InterfaceView interfaceView(content);
            auto press = [&](tt::InputActions actions) {
                interaction.step({ actions, actions }, true);
                for(unsigned i = 0; i < 20 && battle.menuPresentation.busy(); ++i)
                    interaction.step({ tt::InputActions{}, tt::InputActions{} }, true);
            };
            press(tt::InputAction::Confirm); // Ready -> Command (Attack)
            check(interaction.state().stage == tt::BattleMenuStage::Command, "Switch UI did not open command menu");
            press(tt::InputAction::South); // Attack -> Tactic
            press(tt::InputAction::South); // Tactic -> Switch (变阵, original Guard slot)
            check(interaction.state().command == tt::BattleCommandKind::Switch,
                  "Command grid navigation did not reach Switch (变阵) at row 3 col 1");
            press(tt::InputAction::South); // Switch -> Page 2 slot 0: Guard (防御)
            check(interaction.state().command == tt::BattleCommandKind::Guard,
                  "Pressing South past bottom of page 1 did not flip to Guard (防御) on page 2");
            {
                auto bg = battle.render();
                const auto hud = tt::buildBattleHud(battle, interaction.state());
                const auto frame = interfaceView.battle(hud, bg, true);
                check(frame.size() == 320 * 224, "Page 2 Guard command window HUD render failed");
            }
            press(tt::InputAction::North); // Guard -> back to Switch (变阵)
            check(interaction.state().command == tt::BattleCommandKind::Switch,
                  "Pressing North from page 2 Guard did not return to Switch (变阵)");
            {
                auto bg = battle.render();
                const auto hud = tt::buildBattleHud(battle, interaction.state());
                const auto frame = interfaceView.battle(hud, bg, true);
                check(frame.size() == 320 * 224, "Page 1 command window HUD render failed");
            }
            press(tt::InputAction::Confirm); // Command -> List (reserves)
            check(interaction.state().stage == tt::BattleMenuStage::List && interaction.state().listIds.size() == 1 &&
                      interaction.state().listIds.front() == 5,
                  "Switch list did not display reserve character 5");
            {
                auto bg = battle.render();
                const auto hud = tt::buildBattleHud(battle, interaction.state());
                const auto frame = interfaceView.battle(hud, bg, true);
                check(frame.size() == 320 * 224, "Switch reserve list HUD render failed");
            }
            press(tt::InputAction::Confirm); // Confirm reserve 5 -> Target
            press(tt::InputActions{});       // Target initialization tick
            check(interaction.state().stage == tt::BattleMenuStage::Target,
                  "Confirming reserve did not enter enemy target selection");
            const unsigned chosenTarget = interaction.state().target;
            const auto enemyHpBefore = battle.state.units[chosenTarget].hp;
            press(tt::InputAction::Confirm); // Confirm target -> Ready & queued
            check(interaction.state().stage == tt::BattleMenuStage::Ready,
                  "Confirming switch target did not close menu");
            for(unsigned frame = 0;
                frame < 400 && battle.actionsCompleted == 0 && battle.phase == tt::BattlePhase::Running; ++frame)
                interaction.step({ tt::InputActions{}, tt::InputActions{} }, true);
            check(battle.actionsCompleted == 1 && battle.state.party[0].id == 5 &&
                      battle.state.units[chosenTarget].hp < enemyHpBefore && battle.state.clock.meters[0] == 0 &&
                      !battle.state.clock.ready(0),
                  "UI-driven switch did not swap in character 5, immediately attack, and clear ATB");
        }
        std::cout << "PASS " << scenarios << " constructed menu/cancel scenarios, " << renders
                  << " renders; normal-clock held-confirm victory and world return (explicit battle fixtures)\n";
    } catch(const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
