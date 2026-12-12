#pragma once
#include "tt/core/resource_bundle.hpp"
#include "tt/render/interface_view.hpp"
#include "tt/world/credits.hpp"
#include "tt/world/session.hpp"
#include "../../story_checkpoint_fixture.hpp"
#include "../../../src/render/interface_ending_overlay.hpp"
#ifdef _WIN32
#include "../../../src/app/title_screen.hpp"
#endif
#include <limits>
#include <stdexcept>

namespace render_capture {
template <class Emit> void menu(const tt::Content& content, Emit& emit) {
    const tt::InterfaceView view(content);

    tt::MenuPresentation party;
    party.gold = 123;
    party.actors.resize(4);
    for(unsigned i = 0; i < party.actors.size(); ++i) {
        auto& actor = party.actors[i];
        actor.present = true;
        actor.sprite = uint8_t(i + 1);
        actor.level = 5000;
        actor.hp = 123456789;
        actor.maxHp = 987654321;
        actor.mp = 12345678;
        actor.maxMp = 87654321;
        actor.strength = actor.defense = actor.intelligence = actor.speed = 999999;
        actor.remainingXp = 123456789;
    }
    emit("menu-party", view.menu(party), "gold=123");
    party.gold = std::numeric_limits<tt::GoldBalance>::max();
    party.frame = 8;
    party.state.rootRow = 1;
    emit("menu-party", view.menu(party), "gold=18446744073709551615 cursor=1 clock=8");
    party.state.page = tt::MenuPage::Status;
    emit("menu-status", view.menu(party), "actor=0 level=5000");
    party.state.page = tt::MenuPage::Records;
    tt::PartyFormation formation(8, 0);
    formation[0] = 1;
    for(unsigned slot = 0; slot < 3; ++slot)
        party.state.recordPreviews[slot] = tt::recordPreview(123, slot + 2, formation);
    emit("menu-records", view.menu(party), "clock=123 cycles=2,3,4");

    const tt::Inventory inventory(content);
    const auto& economy = content.economy();
    tt::ShopPresentation shop;
    shop.state.stage = tt::ShopStage::Items;
    shop.state.row = 1;
    shop.selected = 1;
    shop.selectedQuantity = 99;
    shop.gold = party.gold;
    shop.labels = &economy.labels();
    shop.actors = { { true, true, 1, tt::ShopComparison::Increase } };
    for(unsigned item = 1; item <= 5; ++item)
        if(const auto* definition = inventory.itemDefinition(item)) shop.rows.push_back({ item, *definition });
    if(shop.rows.size() < 2) throw std::runtime_error("Missing shop fixture items");
    emit("menu-shop", view.shop(shop), "buy row=1 clock=0");
    shop.frame = 8;
    emit("menu-shop", view.shop(shop), "buy row=1 clock=8");
    shop.state.stage = tt::ShopStage::Quantity;
    shop.state.quantity = 99;
    shop.state.sell = true;
    shop.selectedDefinition = shop.rows.front().definition;
    shop.price = 9999999;
    emit("menu-shop", view.shop(shop), "sell quantity=99 unit-price=9999999");

    const auto& recipes = economy.recipes();
    if(recipes.empty() || recipes.front().materials.size() < 2)
        throw std::runtime_error("Missing forge fixture recipe");
    const auto& recipe = recipes.front();
    const auto* product = inventory.itemDefinition(recipe.product.item);
    if(!product) throw std::runtime_error("Missing forge fixture product");
    shop.state = {};
    shop.state.forge = true;
    shop.state.stage = tt::ShopStage::CraftSecond;
    shop.state.firstMaterial = recipe.materials[0].item;
    shop.firstMaterials = { recipe.materials[0].item };
    shop.secondMaterials = { recipe.materials[1].item };
    shop.firstQuantities = { 2 };
    shop.secondQuantities = { 2 };
    emit("menu-forge", view.crafting(shop), "select second material");
    shop.state.stage = tt::ShopStage::CraftConfirm;
    shop.state.secondMaterial = recipe.materials[1].item;
    shop.recipe = recipe;
    shop.recipeProduct = *product;
    emit("menu-forge", view.crafting(shop), "confirm recipe=" + recipe.id);
    shop.state.operation = 1;
    shop.frame = 0;
    emit("menu-forge", view.crafting(shop), "cancel recipe=" + recipe.id);

    tt::WorldSession world(content);
    world.newGame();
    for(unsigned tick = 0; tick < 8000 && !world.talking(); ++tick)
        world.step(tick % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
    if(!world.talking()) throw std::runtime_error("Opening dialogue did not start");
    for(unsigned tick = 0; tick < 56 && world.talking(); ++tick) {
        const auto& dialogue = world.message();
        const auto state =
            tt::Json::array({ tick, dialogue.segment, dialogue.token, dialogue.glyphs.size(), dialogue.waiting,
                              dialogue.opening, dialogue.closing, dialogue.closeFrame });
        emit("ui-dialogue", world.render(), state.dump());
        world.step(dialogue.waiting && tick % 2 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
    }

    auto paging = tt::test::stableNewGameSession(content);
    tt::EventInstruction instruction;
    instruction.operation.op = tt::StoryOp::Message;
    instruction.operation.dialogue = u8"主线/dialogues/孔明·散布阵亡消息";
    std::string next;
    paging->executeEventAction(instruction, next);
    unsigned tick = 0;
    const auto& pagedDialogue = paging->message();
    while(tick < 200 && paging->talking() && !pagedDialogue.waiting) {
        paging->step();
        ++tick;
    }
    if(!pagedDialogue.waiting || pagedDialogue.closing || pagedDialogue.glyphs.size() != 48)
        throw std::runtime_error("Authored paging dialogue did not fill the first page");
    for(unsigned frame = 0; frame < 20 && paging->talking(); ++frame) {
        const unsigned glyphCount = unsigned(pagedDialogue.glyphs.size());
        emit("ui-dialogue-page", paging->render(),
             tt::Json::array({ tick + frame, pagedDialogue.token, glyphCount, pagedDialogue.waiting }).dump());
        paging->step(frame == 1 ? tt::InputAction::Confirm : tt::InputActions{});
    }
    if(pagedDialogue.glyphs.size() <= 48)
        throw std::runtime_error("Authored paging dialogue did not print beyond the first page");

    tt::Credits credits(content);
    credits.begin();
    for(unsigned tick = 0; tick <= 72; ++tick) {
        if(tick % 8 == 0)
            emit("ui-credits", credits.render(), tt::Json::array({ tick, credits.phase, credits.card }).dump());
        credits.step(uint16_t(tick));
    }
    credits.beginEnding();
    auto ending = credits.render();
    tt::drawEndingPrompt(content, ending, 2, true);
    emit("ui-ending", ending, "cycle=2 next-cycle=true");
    ending = credits.render();
    tt::drawEndingPrompt(content, ending, 5, false);
    emit("ui-ending", ending, "cycle=5 next-cycle=false");

#ifdef _WIN32
    const tt::ResourceBundle resources(content);
    TitleScreen title(resources);
    for(unsigned tick = 0; tick <= 12; ++tick) {
        if(tick % 6 == 0) emit("ui-title-attract", title.render(), std::to_string(tick));
        title.advance();
    }
    title.activateMenu();
    for(unsigned tick = 0; tick < 120 && title.transitioning(); ++tick) {
        if(tick < 16 || tick >= 47) emit("ui-title-transition", title.render(), std::to_string(tick));
        title.advance();
    }
    if(!title.menuReady()) throw std::runtime_error("Opening title transition did not finish");
    emit("ui-title-selection", title.render(), "choice=start");
    title.showMenu(1);
    emit("ui-title-selection", title.render(), "choice=continue");
#endif
}
}
