#include "tt/render/world_view.hpp"
#include "tt/scene/motion.hpp"
#include "tt/rules/combat.hpp"
#include "tt/world/credits.hpp"
#include "tt/world/map_progress.hpp"
#include "tt/world/terrain.hpp"
#include "tt/story/campaign.hpp"
#include "world_view_fixture.hpp"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition, const char* message) {
    if(!condition) throw std::runtime_error(message);
}
template <class Operation> void rejects(Operation operation) {
    bool rejected = false;
    try {
        operation();
    } catch(const std::exception&) { rejected = true; }
    check(rejected, "Invalid world view operation was accepted");
}
}

int main(int argc, char** argv) {
    try {
        check(argc == 2, "Expected current compiled resources");
        std::array<uint32_t, 96> extended{};
        extended[79] = 0x123456;
        const auto sheet = tt::SpriteColors::sheet(extended, 16);
        const auto fifth = tt::SpriteColors::local(extended, 64, 16);
        check(sheet.find(16) == nullptr && sheet.find(tt::SpriteColors::unbound) == nullptr &&
                  sheet.find(tt::SpriteColors::sheetBase + 79) == &extended[79] && fifth.find(15) == &extended[79] &&
                  !fifth.find(16),
              "Sprite bindings truncated or crossed colour rows");
        extended[79] = 0xabcdef;
        check(*fifth.find(15) == 0xabcdef, "Sprite binding copied stale palette data");
        rejects([&] { tt::SpriteColors::local(extended, 81, 16); });
        rejects([&] { tt::SpriteColors::sheet(extended, 97); });
        tt::SceneBody tint;
        tint.width = tint.height = 1;
        tint.palette = tt::Palette(80);
        tint.palette[79] = 0xabcdef;
        tint.tilePixels.assign(64, 15);
        tint.cells.assign(16, tt::TileCell{ 0, 4 });
        const tt::Scene tinted(std::move(tint));
        check(tinted.render(0, 0, 1, 1).front() == 0xabcdef, "Fifth scene colour row was truncated");
        tt::Palette shortPalette;
        rejects([&] { tinted.render(0, 0, 1, 1, &shortPalette); });
        tt::Content content(tt::fs::u8path(argv[1]));
        tt::CombatRules rules(content.combatCatalog());
        tt::WorldView view(content);
        tt::Scene scene = tt::test::worldScene(tt::Json::object(), content.root);
        tt::WorldViewOptions options;
        options.palette = tt::WorldView::palette(scene);
        tt::SceneActors actors(rules.characterCatalog());
        const auto background = view.renderBackground(scene, options);
        std::vector<uint32_t> backgroundFrame;
        view.renderBackgroundInto(backgroundFrame, scene, options);
        check(backgroundFrame == background, "WorldView::renderBackgroundInto differs from renderBackground");
        const auto backgroundCapacity = backgroundFrame.capacity();
        view.renderBackgroundInto(backgroundFrame, scene, options);
        check(backgroundFrame.capacity() == backgroundCapacity,
              "WorldView::renderBackgroundInto reallocated a sufficient buffer");
        actors.place({ "hero", tt::SceneActorReference::character(1),
                       tt::ScenePosition{ 64, 80, tt::ActorFacing::North, 0, false, std::nullopt, {} } });
        const auto single = view.render(scene, actors, options);
        check(single.size() == 320 * 224 && single != background, "First character did not render");
        for(const tt::FrameSize viewport : { tt::FrameSize{ 73, 91 }, tt::FrameSize{ 387, 259 } }) {
            auto alternate = options;
            alternate.viewport = viewport;
            const auto result = view.render(scene, actors, alternate);
            check(result.size() == viewport.pixels(), "World renderer ignored viewport");
            for(int y = 0; y < std::min(viewport.height, 224); ++y)
                for(int x = 0; x < std::min(viewport.width, 320); ++x)
                    check(result[viewport.offset(x, y)] == single[y * 320 + x], "Changed actor clipping or row stride");
            std::vector<int16_t> offsets(viewport.height, 0);
            alternate.wave = offsets.data();
            alternate.waveRows = offsets.size();
            check(view.render(scene, actors, alternate) == result, "Zero displacement changed a resized frame");
            --alternate.waveRows;
            rejects([&] { view.render(scene, actors, alternate); });
        }
        std::vector<uint32_t> composedFrame;
        view.renderInto(composedFrame, scene, actors, options);
        check(composedFrame == single, "WorldView::renderInto differs from render");
        const auto composedCapacity = composedFrame.capacity();
        view.renderInto(composedFrame, scene, actors, options);
        check(composedFrame.capacity() == composedCapacity, "WorldView::renderInto reallocated a sufficient buffer");
        std::vector<uint32_t> sceneFrame;
        scene.renderInto(sceneFrame, 0, 0, 320, 224);
        check(sceneFrame == scene.render(0, 0, 320, 224), "Scene::renderInto differs from render");
        const auto sceneCapacity = sceneFrame.capacity();
        scene.renderInto(sceneFrame, 0, 0, 320, 224);
        check(sceneFrame.capacity() == sceneCapacity, "Scene::renderInto reallocated a sufficient buffer");
        actors.place({ "guest", tt::SceneActorReference::character(8),
                       tt::ScenePosition{ 160, 80, tt::ActorFacing::North, 0, false, std::nullopt, {} } });
        const auto together = view.render(scene, actors, options);
        check(together != single, "Second character did not render independently");
        auto alone = actors;
        alone.erase("guest");
        check(view.render(scene, alone, options) == single, "Second character changed the first character image");

        tt::SceneMotion motion;
        motion.begin(actors, tt::SceneMotionKind::Pixel, { { "hero", 80, 96, 0 }, { "guest", 176, 96, 0 } });
        for(unsigned frame = 0; frame < 100 && motion.busy(); ++frame) motion.step(actors, frame);
        check(!motion.busy() && actors.actor("hero").position.x == 80 && actors.actor("guest").position.x == 176,
              "Named movement did not reach both rendered characters");
        check(view.render(scene, actors, options) != together, "Movement did not change the rendered scene");
        const tt::ResourceBundle resources(content.root);
        tt::Scene loaded;
        loaded.load(resources, "assets/scenes/0106_010D");
        check(!loaded.body().cells.empty() && loaded.body().cells.size() == size_t(loaded.width * loaded.height * 16),
              "Declared scene did not load");
        const auto* before = &loaded.body();
        rejects([&] { loaded.load(resources, "assets/scenes/missing"); });
        check(&loaded.body() == before, "Rejected scene load changed the current map");

        // Youzhou building foreground bands: all seven visuals share the same masks, a character behind
        // the shop roof is clipped, and the door threshold plus the mansion guard stay visible.
        for(const char* visual : { "0300", "0301", "0302", "0303", "0304", "0305", "0306" }) {
            tt::Scene shop;
            shop.load(resources, std::string("assets/scenes/7000_") + visual);
            check(shop.hasForegroundPixel(160, 370), "Youzhou shop roof lacks its foreground mask");
            check(!shop.hasForegroundPixel(160, 440), "Youzhou shop door threshold must stay unfenced");
        }
        tt::Scene beiping;
        beiping.load(resources, "assets/scenes/7000_0300");
        tt::WorldViewOptions shopOptions;
        shopOptions.cameraY = 288;
        shopOptions.palette = tt::WorldView::palette(beiping);
        const auto shopBackground = view.renderBackground(beiping, shopOptions);
        tt::SceneActors behind(rules.characterCatalog());
        behind.place({ "hero",
                       tt::SceneActorReference::character(1),
                       { 160, 351, tt::ActorFacing::North, 0, false, std::nullopt, {} } });
        const auto occluded = view.render(beiping, behind, shopOptions);
        unsigned foregroundChanges = 0, openChanges = 0;
        for(int y = 0; y < 224; ++y)
            for(int x = 0; x < 320; ++x) {
                const size_t offset = size_t(y) * 320 + x;
                if(occluded[offset] == shopBackground[offset]) continue;
                if(beiping.hasForegroundPixel(x, y + shopOptions.cameraY))
                    ++foregroundChanges;
                else
                    ++openChanges;
            }
        check(foregroundChanges == 0 && openChanges > 0,
              "Character behind the Youzhou shop roof was not occluded by the foreground band");
        tt::SceneActors front(rules.characterCatalog());
        front.place({ "hero",
                      tt::SceneActorReference::character(1),
                      { 160, 470, tt::ActorFacing::North, 0, false, std::nullopt, {} } });
        const auto frontPixels = view.render(beiping, front, shopOptions);
        unsigned frontChanges = 0;
        for(size_t index = 0; index < shopBackground.size(); ++index)
            if(frontPixels[index] != shopBackground[index]) ++frontChanges;
        check(frontChanges > 0, "Character in front of the Youzhou shop door was falsely occluded");
        tt::WorldViewOptions gateOptions;
        gateOptions.palette = tt::WorldView::palette(beiping);
        const auto gateBackground = view.renderBackground(beiping, gateOptions);
        tt::SceneActors guard(rules.characterCatalog());
        guard.place({ "guard",
                      tt::SceneActorReference::character(8),
                      { 224, 95, tt::ActorFacing::North, 0, false, std::nullopt, {} } });
        const auto guardPixels = view.render(beiping, guard, gateOptions);
        unsigned guardChanges = 0;
        for(size_t index = 0; index < gateBackground.size(); ++index)
            if(guardPixels[index] != gateBackground[index]) ++guardChanges;
        check(guardChanges > 0, "Mansion guard was falsely occluded by the gate foreground");
        check(!beiping.hasForegroundPixel(232, 48), "Mansion guard cell must not carry a foreground mask");

        // FIX-08: compiled progress rules must preserve door passage semantics and
        // stay inside every scene variant.
        {
            const auto catalog = content.worldMapCatalog();
            const auto loadScene = [&](const std::string& name) {
                return tt::test::worldScene(tt::Json{ { "scene", name } }, content.root);
            };
            const auto walkable = [](const tt::Scene& scene, const std::vector<tt::Passage>& passage, int x, int y) {
                tt::MapTerrain terrain(scene.width, scene.height, passage);
                const auto* cell = terrain.at(x, y);
                return cell && cell->walkable(tt::TravelMode::Normal);
            };

            tt::Campaign mechanisms(*content.storyCatalog());
            for(const char* flag : { "进度·四机关迷宫-机关室一·音效", "进度·四机关迷宫-机关室二·音效",
                                     "进度·四机关迷宫-机关室五·音效", "进度·四机关迷宫-机关室四·音效" })
                check(mechanisms.setMapFlag(flag, true), "Missing four-mechanism progress flag");
            auto mechanismScene = loadScene("2804_2811");
            auto mechanismPassage = mechanismScene.body().passage;
            tt::MapTriggers mechanismTriggers;
            tt::applyMapProgress(*catalog, 10244, mechanisms, mechanismPassage, mechanismTriggers);
            for(int y = 4; y <= 7; ++y)
                check(walkable(mechanismScene, mechanismPassage, 4, y),
                      "Four-mechanism progress did not open its cell");

            tt::Campaign switchOne(*content.storyCatalog());
            check(switchOne.setMapFlag("进度·左慈洞府-内府·音效·其二", true), "Missing switch progress flag");
            auto switchScene = loadScene("1601_1604");
            auto switchPassage = switchScene.body().passage;
            tt::MapTriggers switchTriggers;
            tt::applyMapProgress(*catalog, 5633, switchOne, switchPassage, switchTriggers);
            check(!walkable(switchScene, switchPassage, 12, 9), "Switch progress failed to close the first door");
            check(walkable(switchScene, switchPassage, 15, 12), "Switch progress failed to open the second door");

            tt::Campaign switchTwo(*content.storyCatalog());
            check(switchTwo.setMapFlag("进度·左慈洞府-内府·音效·其三", true), "Missing switch progress flag");
            switchPassage = switchScene.body().passage;
            switchTriggers.clear();
            tt::applyMapProgress(*catalog, 5633, switchTwo, switchPassage, switchTriggers);
            check(!walkable(switchScene, switchPassage, 24, 9), "Switch progress failed to close the third door");
            check(walkable(switchScene, switchPassage, 27, 12), "Switch progress failed to open the fourth door");

            tt::Campaign indoor(*content.storyCatalog());
            check(indoor.setMapFlag("进度·徐州-主街·曹操剧情·其三·其二", true), "Missing indoor progress flag");
            for(const auto& name :
                { "0301_0307", "0302_0308", "0303_0309", "0304_030A", "0305_030B", "0306_030C", "0307_030D" }) {
                const unsigned map = unsigned(std::stoul(std::string(name).substr(0, 4), nullptr, 16));
                check(catalog->progressRules(uint16_t(map)).empty(),
                      "Indoor map still declares main-map progress cells");
                auto scene = loadScene(name);
                auto passage = scene.body().passage;
                tt::MapTriggers triggers;
                tt::applyMapProgress(*catalog, uint16_t(map), indoor, passage, triggers);
            }
        }

        // The staff card keeps a palette place per pixel: the highlight cycle works on the live palette
        // rows 33..47 and must change the card on screen.
        tt::Credits credits(content);
        credits.begin();
        for(unsigned frame = 0; frame < 400 && credits.card != 0; ++frame) credits.step(uint16_t(frame));
        check(credits.card == 0, "Credits did not reach the first staff card");
        const auto staff = credits.render();
        for(unsigned frame = 0; frame < 64; ++frame) credits.step(uint16_t(frame));
        unsigned relit = 0;
        const auto highlighted = credits.render();
        for(size_t i = 0; i < staff.size(); ++i)
            if(staff[i] != highlighted[i]) ++relit;
        check(relit > 0, "Credits highlight did not reach the staff card pixels");
        std::cout << "PASS manifest-backed scene and character rendering, independent images, named movement and "
                     "atomic rejection\n";
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
