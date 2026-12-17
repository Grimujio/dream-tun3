#include "../src/app/display_mode_button.hpp"
#include "../src/platform/sdl_client_surface.hpp"
#include "../src/render/interface_ending_overlay.hpp"
#include "../src/render/interface_plane.hpp"
#include "source_fixture_bundle.hpp"
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>
#include "tt/render/interface_view.hpp"
#include "tt/world/session.hpp"

namespace {
void require(bool ok, const char* message) {
    if(!ok) throw std::runtime_error(message);
}

void verifyPagedPanels(const tt::Content& original) {
    auto font = tt::ResourceBundle(original).json("font_glyphs.json");
    auto items = tt::ResourceBundle(original).json("items.json");
    auto skills = tt::ResourceBundle(original).json("skills.json");
    auto row = [](tt::Json& rows, unsigned id) -> tt::Json& {
        const auto found =
            std::find_if(rows.begin(), rows.end(), [id](const auto& value) { return value.at("id") == id; });
        if(found == rows.end()) throw std::runtime_error("Missing panel fixture resource");
        return *found;
    };
    const auto itemName = tt::utf8Glyphs(u8"回春药测试");
    const auto skillName = tt::utf8Glyphs(u8"高阶夺魂计");
    const auto glyphs = tt::utf8Glyphs(u8"测试高");
    font["glyphs"][std::to_string(skillName[1])] = font["glyphs"].at(std::to_string(glyphs[0]));
    std::vector<unsigned> longDescription(14, glyphs[0]);
    longDescription.insert(longDescription.end(), { glyphs[2], '\n', glyphs[1] });
    auto& item = row(items.at("items"), 1);
    item["name_glyphs"] = itemName;
    item["description_glyphs"] = longDescription;
    auto& skill = row(skills.at("skills"), 14);
    skill["name_glyphs"] = skillName;
    skill["description_glyphs"] = longDescription;
    const auto root = tt::test::sourceFixtureBundle(original.root, "test-output/win32-presentation/text-content",
                                                    { { "schema", 2 },
                                                      { "resources",
                                                        { { "font_glyphs.json", std::move(font) },
                                                          { "items.json", std::move(items) },
                                                          { "skills.json", std::move(skills) } } } });
    const tt::Content content(root);
    const tt::InterfaceView view(content);
    const auto assets = content.interfaceAssets();
    const auto ink = assets->menu.palette[2];
    const auto expectGlyph = [&](const auto& pixels, int x, int y, unsigned id, uint32_t color) {
        const auto& rows = content.dialogueGlyph(id);
        bool present = false;
        for(int dy = 0; dy < 16; ++dy)
            for(int dx = 0; dx < 16; ++dx)
                if(rows[dy] & (0x8000u >> dx)) {
                    present = true;
                    if(pixels[(y + dy) * 320 + x + dx] != color)
                        throw std::runtime_error("Panel glyph " + std::to_string(id) + " did not render at " +
                                                 std::to_string(x) + "," + std::to_string(y));
                }
        require(present, "Panel fixture selected a blank glyph");
    };

    tt::MenuPresentation menu;
    menu.actors.resize(1);
    auto& actor = menu.actors.front();
    actor.present = true;
    actor.sprite = 1;
    actor.mp = 999;
    menu.state.page = tt::MenuPage::Items;
    menu.state.stage = tt::MenuStage::List;
    menu.bagEntries = { { 0, 1, 19 }, { 1, 2, 21 } };
    const auto itemsFirst = view.menu(menu);
    expectGlyph(itemsFirst, 72, 80, itemName.front(), ink);
    menu.frame = 120;
    const auto itemsNext = view.menu(menu);
    expectGlyph(itemsNext, 72, 80, itemName.back(), ink);
    expectGlyph(itemsNext, 48, 48, glyphs[2], ink);
    menu.frame = 240;
    const auto itemsLast = view.menu(menu);
    expectGlyph(itemsLast, 48, 48, glyphs[1], ink);
    for(int y = 80; y < 96; ++y)
        for(int x = 88; x < 136; ++x)
            require(itemsNext[y * 320 + x] != ink, "Item name page left stale text in its slot");

    menu.state.page = tt::MenuPage::Tactics;
    actor.tactics = { 14 };
    expectGlyph(view.menu(menu), 48, 80, glyphs[1], ink);

    menu.state.page = tt::MenuPage::Status;
    menu.state.stage = tt::MenuStage::Overview;
    actor.specialSkills = { 1, 1, 1, 1, 1, 14 };
    constexpr int statusColumns = 8;
    const auto& status = assets->menu.statusLeft;
    const auto firstSlot = std::find_if(status.begin(), status.end(), [&](const tt::TileCell& cell) {
        return cell.tile == assets->menu.skillTileBase;
    });
    require(firstSlot != status.end(), "Status layout lost its first special-skill slot");
    const auto offset = firstSlot - status.begin();
    const int specialX = 56 + int(offset % statusColumns) * 8;
    const int specialY = 64 + int(offset / statusColumns) * 8;
    menu.frame = 240;
    expectGlyph(view.menu(menu), specialX, specialY, skillName.front(), ink);
    menu.frame = 360;
    expectGlyph(view.menu(menu), specialX, specialY, skillName.back(), ink);

    std::string traitDetails;
    for(unsigned glyph = 0; glyph < 8 * 15; ++glyph) traitDetails += u8"测";
    traitDetails += u8"高";
    actor.traits = { { 1, 1, true, u8"测试测试高", traitDetails }, { 2, 1, true, u8"测试", "" } };
    menu.frame = 120;
    expectGlyph(view.menu(menu), 192, 160, glyphs[1], ink);
    menu.state.stage = tt::MenuStage::List;
    expectGlyph(view.menu(menu), 40, 82, glyphs[2], ink);

    tt::BattleView battle(content);
    battle.begin(tt::CombatSetup{});
    tt::BattleHudPresentation hud;
    hud.atlas = &battle.tileAtlas();
    hud.palette = &battle.colors();
    hud.command = tt::BattleCommandKind::Tactic;
    hud.menu.panel = tt::BattlePanel::List;
    hud.menu.listTextReady = true;
    hud.listIds = { 1, 2, 3, 4, 5, 6, 14 };
    hud.listValues.assign(hud.listIds.size(), 99);
    hud.menu.displayedList.begin(6, unsigned(hud.listIds.size()));
    const auto logical = hud.menu.displayedList.cursor;
    require(hud.menu.displayedList.hasSelectedEntry() && hud.menu.displayedList.index() == 6,
            "The last-page tactic did not have a visible row");
    const auto& battleMap = assets->battle.listMap;
    const auto skillSlot = std::find_if(battleMap.begin(), battleMap.end(), [&](const tt::TileCell& cell) {
        return cell.tile == assets->battle.listTextTileBase + logical * 16;
    });
    require(skillSlot != battleMap.end(), "Battle list lost the last-page tactic slot");
    const auto battleOffset = skillSlot - battleMap.begin();
    const int x = 120 + int(battleOffset % 21) * 8, y = 152 + int(battleOffset / 21) * 8;
    std::vector<uint32_t> first(320 * 224, 0), last = first;
    view.battle(hud, first, false);
    hud.frame = 120;
    view.battle(hud, last, false);
    expectGlyph(first, x, y, skillName.front(), hud.palette->at(2));
    expectGlyph(last, x, y, skillName.back(), hud.palette->at(2));
    for(int row = 0; row < 224; ++row)
        for(int column = 0; column < 320; ++column) {
            const auto at = row * 320 + column;
            if(row >= y && row < y + 16 && column >= x + 16 && column < x + 64)
                require(last[at] == hud.palette->at(11), "Battle name page left stale text in the slot");
            if(row < y || row >= y + 16 || column < x || column >= x + 64)
                require(last[at] == first[at], "Paged battle skill name overwrote its cost or a neighboring row");
        }
}

struct SdlTarget {
    SDL_Surface* pixels;
    SDL_Renderer* renderer;

    SdlTarget(int width, int height)
        : pixels(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_XRGB8888)),
          renderer(pixels ? SDL_CreateSoftwareRenderer(pixels) : nullptr) {
        if(!renderer) {
            SDL_DestroySurface(pixels);
            throw std::runtime_error(std::string("Cannot create an SDL software target: ") + SDL_GetError());
        }
    }
    ~SdlTarget() {
        SDL_DestroyRenderer(renderer);
        SDL_DestroySurface(pixels);
    }
    SdlTarget(const SdlTarget&) = delete;
    SdlTarget& operator=(const SdlTarget&) = delete;

    uint32_t at(int x, int y) const {
        const auto* row = static_cast<const unsigned char*>(pixels->pixels) + y * pixels->pitch;
        return reinterpret_cast<const uint32_t*>(row)[x] & 0xffffffu;
    }
};

void present(SdlClientSurface& surface, const std::vector<uint32_t>& frame, FrameViewport viewport) {
    if(!surface.present(frame, viewport))
        throw std::runtime_error(std::string("SDL present failed: ") + SDL_GetError());
}

int sample(int coordinate, int sourceSize, int targetSize) {
    // The GDI baseline samples the center of each destination pixel.
    return int((2LL * coordinate + 1) * sourceSize / (2LL * targetSize));
}

void compare(const SdlTarget& target, const std::vector<uint32_t>& pixels, int sourceStride, int sourceHeight,
             int sourceLeft, int sourceWidth, int destLeft, int destTop, int destWidth, int destHeight,
             unsigned& pixelChecks) {
    for(int y = 0; y < target.pixels->h; ++y)
        for(int x = 0; x < target.pixels->w; ++x) {
            uint32_t expected = 0;
            if(x >= destLeft && x < destLeft + destWidth && y >= destTop && y < destTop + destHeight)
                expected = pixels[sample(y - destTop, sourceHeight, destHeight) * sourceStride + sourceLeft +
                                  sample(x - destLeft, sourceWidth, destWidth)];
            require(target.at(x, y) == expected, "SDL presentation changed a sampled pixel");
            ++pixelChecks;
        }
}

void checkWindowPresentation(unsigned& pixelChecks) {
    std::vector<uint32_t> frame(320 * 224);
    for(int y = 0; y < 224; ++y)
        for(int x = 0; x < 320; ++x) frame[y * 320 + x] = 0x800000u | unsigned(y * 320 + x);
    for(const auto& size :
        { std::pair{ 320, 224 }, std::pair{ 640, 448 }, std::pair{ 1280, 896 }, std::pair{ 1280, 860 },
          std::pair{ 1305, 881 }, std::pair{ 641, 800 }, std::pair{ 200, 100 } }) {
        const auto [width, height] = size;
        SdlTarget target(width, height);
        SdlClientSurface surface;
        surface.attach(target.renderer);
        present(surface, frame, FrameViewport{ 320, 224, 320, 320, false });
        compare(target, frame, 320, 224, 0, 320, 0, 0, width, height, pixelChecks);

        FrameViewport viewport{ 320, 224, 320, 320, false };
        int x = width / 2, y = height / 2;
        require(viewport.mapInput(x, y, width, height) && x == (width / 2 * 320) / width &&
                    y == (height / 2 * 224) / height,
                "Center click mapped incorrectly");
        x = 0;
        y = 0;
        require(viewport.mapInput(x, y, width, height) && x == 0 && y == 0, "Origin click mapped incorrectly");
        x = width - 1;
        y = height - 1;
        require(viewport.mapInput(x, y, width, height) && x == (width - 1) * 320 / width &&
                    y == (height - 1) * 224 / height,
                "Bottom-right click mapped incorrectly");
        for(const auto& outside :
            { std::pair{ -1, 0 }, std::pair{ 0, -1 }, std::pair{ width, 0 }, std::pair{ 0, height } }) {
            x = outside.first;
            y = outside.second;
            require(!viewport.mapInput(x, y, width, height), "Click outside the client area was accepted");
        }
        x = y = 0;
        require(!viewport.mapInput(x, y, 0, height) && !viewport.mapInput(x, y, width, 0),
                "Click in an empty client area was accepted");
    }

    {
        SdlTarget target(512, 448);
        SdlClientSurface surface;
        surface.attach(target.renderer);
        present(surface, frame, FrameViewport{ 320, 224, 320, 256, false });
        compare(target, frame, 320, 224, 32, 256, 0, 0, 512, 448, pixelChecks);
    }

    {
        SdlTarget target(800, 448);
        SdlClientSurface surface;
        surface.attach(target.renderer);
        FrameViewport viewport{ 320, 224, 320, 320, true };
        present(surface, frame, viewport);
        compare(target, frame, 320, 224, 0, 320, 80, 0, 640, 448, pixelChecks);
        int x = 77, y = 200;
        require(!viewport.mapInput(x, y, 800, 448), "A click in the side border reached the game");
        x = 80;
        y = 0;
        require(viewport.mapInput(x, y, 800, 448) && x == 0 && y == 0, "Letterboxed origin mapped incorrectly");
    }

    {
        SdlTarget target(800, 448);
        SdlClientSurface surface;
        surface.attach(target.renderer);
        tt::WorldLayeredFrame layered;
        layered.sceneKey = &layered;
        layered.mapWidth = layered.mapHeight = 2;
        layered.palette[0] = 0x123456u;
        layered.renderMapLayers = [](std::vector<uint32_t>& bg, std::vector<uint32_t>& fg) {
            bg.assign(4, 0x123456u);
            fg.assign(4, 0);
        };
        require(surface.presentLayered(layered, true), "Layered fit presentation failed");
        require(target.at(0, 0) == 0, "Layered fit left a side bar unpainted");
        require(target.at(400, 224) == 0x123456u, "Layered fit did not paint the game area");
        require(target.at(799, 447) == 0, "Layered fit painted outside the game area");
        require(surface.presentLayered(layered, false), "Layered stretch presentation failed");
        require(target.at(0, 0) == 0x123456u, "Layered stretch left a corner black");
        require(target.at(799, 447) == 0x123456u, "Layered stretch did not cover the output");
    }

    {
        SdlTarget target(400, 300);
        DisplayModeButton button;
        button.layout(400.0f, 300.0f, SDL_Rect{ 0, 0, 400, 300 });
        require(button.hitTest(373.0f, 27.0f), "Display button did not cover its centre");
        require(!button.hitTest(200.0f, 150.0f), "Display button claimed the screen centre");
        button.render(target.renderer, 400, 300, false);
        require(SDL_FlushRenderer(target.renderer), "Cannot flush the display button");
        require(target.at(10, 10) == 0, "Display button painted outside its corner");
        require(target.at(373, 27) != 0, "Display button did not paint its centre");
    }

    SdlTarget first(15, 10), second(17, 11);
    SdlClientSurface surface;
    std::vector<uint32_t> padded(9 * 5, 0xff0088u);
    for(int y = 0; y < 5; ++y)
        for(int x = 0; x < 7; ++x) padded[y * 9 + x] = 0x800000u | unsigned(y * 32 + x);
    FrameViewport full{ 7, 5, 9, 7, false }, cropped{ 7, 5, 9, 3, false };
    auto draw = [&](SdlTarget& target) {
        surface.attach(target.renderer);
        present(surface, padded, full);
        compare(target, padded, 9, 5, 0, 7, 0, 0, target.pixels->w, target.pixels->h, pixelChecks);
        present(surface, padded, cropped);
        compare(target, padded, 9, 5, 2, 3, 0, 0, target.pixels->w, target.pixels->h, pixelChecks);
        // Repaint the whole frame over a different target color after the clip is removed.
        require(SDL_FillSurfaceRect(target.pixels, nullptr, 0xff00ffu), "Cannot fill SDL test target");
        present(surface, padded, cropped);
        compare(target, padded, 9, 5, 2, 3, 0, 0, target.pixels->w, target.pixels->h, pixelChecks);
        // Modify a visible pixel near the end of the same allocation, along
        // with row padding. Repaint must use the new visible value.
        padded[4 * 9 + 4] ^= 0x007f00u;
        padded[4 * 9 + 8] ^= 0x000001u;
        present(surface, padded, cropped);
        compare(target, padded, 9, 5, 2, 3, 0, 0, target.pixels->w, target.pixels->h, pixelChecks);
        // Changing the source height invalidates the sample map even when
        // both source heights expand to the same output texture height.
        present(surface, padded, FrameViewport{ 7, 4, 9, 3, false });
        compare(target, padded, 9, 4, 2, 3, 0, 0, target.pixels->w, target.pixels->h, pixelChecks);
        // An odd fit leaves black side bars and uses fractional scaling.
        FrameViewport fit{ 7, 5, 9, 3, true };
        const auto fitted = fit.destination(target.pixels->w, target.pixels->h);
        require(fitted.w == 3 * target.pixels->h / 5 && fitted.h == target.pixels->h,
                "Odd viewport fit left the wrong amount of space");
        present(surface, padded, fit);
        compare(target, padded, 9, 5, 2, 3, fitted.x, 0, fitted.w, fitted.h, pixelChecks);
        int x = fitted.x + fitted.w - 1, y = fitted.h - 1;
        require(fit.mapInput(x, y, target.pixels->w, target.pixels->h) && x == 4 && y == 4,
                "Cropped fit click lost its logical offset");
        surface.reset();
    };
    for(unsigned i = 0; i < 20; ++i) draw(i % 2 ? first : second);
}
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "usage: presentation_tests content");
        unsigned pixelChecks = 0;
        checkWindowPresentation(pixelChecks);
        SdlTarget target(640, 448);
        SdlClientSurface surface;
        surface.attach(target.renderer);
        tt::Content content(tt::fs::u8path(argv[1]));
        verifyPagedPanels(content);
        const std::vector<uint32_t> longText{ 39640, 22842, 39746, 35745, 27979, '\n', 35797 };
        const auto firstTextPage = tt::textPage(longText, 64, 0, false);
        const auto overflowTextPage = tt::textPage(longText, 64, 120, false);
        const auto finalTextPage = tt::textPage(longText, 64, 240, false);
        require(firstTextPage.first == 0 && firstTextPage.end == 4 && overflowTextPage.first == 4 &&
                    overflowTextPage.end == 5 && finalTextPage.first == 6 && finalTextPage.end == 7,
                "Panel text lost a wrapped or explicit final line");
        std::vector<uint32_t> textPixels(320 * 224, 0x123456);
        tt::panelText(content, textPixels, longText, 48, 64, 0xffffff, 112, 240);
        unsigned textInk = 0;
        for(int y = 0; y < 224; ++y) {
            for(int x = 0; x < 320; ++x) {
                const auto pixel = textPixels[y * 320 + x];
                if(x >= 48 && x < 112 && y >= 64 && y < 80)
                    textInk += pixel == 0xffffff;
                else
                    require(pixel == 0x123456, "Last page wrote pixels outside its layout");
            }
        }
        require(textInk > 0, "Last page was never rendered");
        auto inkPixels = [&](const std::vector<uint32_t>& pixels, int left, int top, int right, int bottom,
                             uint32_t ink) {
            unsigned count = 0;
            for(int y = top; y < bottom; ++y)
                for(int x = left; x < right; ++x)
                    if(pixels[y * 320 + x] == ink) ++count;
            return count;
        };
        auto writePpm = [&](const tt::fs::path& path, const std::vector<uint32_t>& pixels) {
            tt::fs::create_directories(path.parent_path());
            std::ofstream file(path, std::ios::binary);
            file << "P6\n320 224\n255\n";
            for(const auto pixel : pixels) {
                const char rgb[] = { char(pixel >> 16), char(pixel >> 8), char(pixel) };
                file.write(rgb, 3);
            }
            require(bool(file), "Cannot write presentation screenshot");
        };
        std::vector<uint32_t> endingFrame(320 * 224, 0x123456);
        tt::drawEndingPrompt(content, endingFrame, 2, true);
        require(endingFrame.size() == 320 * 224 && inkPixels(endingFrame, 24, 196, 168, 212, 0xffffff) &&
                    inkPixels(endingFrame, 184, 196, 296, 212, 0xffffff),
                "Ending prompt did not render both cycle actions");
        writePpm("test-output/win32-presentation/ending-cycle-prompt.ppm", endingFrame);
        std::fill(endingFrame.begin(), endingFrame.end(), 0x123456);
        tt::drawEndingPrompt(content, endingFrame, 5, false);
        require(inkPixels(endingFrame, 16, 196, 304, 212, 0xffffff) &&
                    !inkPixels(endingFrame, 0, 212, 320, 224, 0xffffff),
                "Fifth-cycle ending prompt overflowed the 320x224 frame");
        writePpm("test-output/win32-presentation/ending-cycle-limit.ppm", endingFrame);

        tt::PartyFormation recordParty(8, 0);
        recordParty[0] = 1;
        tt::MenuPresentation records;
        records.frame = 0;
        records.actors.resize(1);
        records.state.page = tt::MenuPage::Records;
        records.state.stage = tt::MenuStage::Overview;
        for(unsigned slot = 0; slot < 3; ++slot)
            records.state.recordPreviews[slot] = tt::recordPreview(123, 1, recordParty);
        tt::InterfaceView interfaceView(content);
        const auto interfaceAssets = content.interfaceAssets();
        require(interfaceAssets->battle.commandXy[0] == 8 && interfaceAssets->battle.enemyWindow[0].tile == 256,
                "Battle interface layout was not decoded from the authored template");
        require(!interfaceAssets->characterInterfaces.empty() &&
                    interfaceAssets->worldActorInterface(1).nameGlyphs[0] != 0,
                "Character interface layouts were not decoded");
        tt::ShopPresentation nineActors;
        nineActors.state.stage = tt::ShopStage::Action;
        nineActors.labels = &content.economy().labels();
        nineActors.actors.resize(9);
        for(auto& actor : nineActors.actors) {
            actor.present = true;
            actor.sprite = 1;
        }
        const auto nineActorShop = interfaceView.shop(nineActors);
        require(nineActorShop.size() == 320 * 224, "Shop rendering must support more than eight actors");
        const auto cycleOne = interfaceView.menu(records);
        for(unsigned slot = 0; slot < 3; ++slot)
            records.state.recordPreviews[slot] = tt::recordPreview(123, slot + 2, recordParty);
        const auto laterCycles = interfaceView.menu(records);
        bool changed[3]{}, outside = false;
        for(int y = 0; y < 224; ++y)
            for(int x = 0; x < 320; ++x) {
                if(cycleOne[y * 320 + x] == laterCycles[y * 320 + x]) continue;
                bool known = false;
                for(unsigned slot = 0; slot < 3; ++slot) {
                    const int top = int((5 + slot * 8) * 8);
                    if(y >= top && y < top + 16 && x >= 208 && x < 264) {
                        changed[slot] = true;
                        known = true;
                    }
                }
                outside = outside || !known;
            }
        require(changed[0] && changed[1] && changed[2] && !outside,
                "Save-slot playthrough labels were missing, misplaced or drawn over the slot border");
        writePpm("test-output/win32-presentation/records-three-cycles.ppm", laterCycles);

        // FIX-23: packed numbers must be stamped into the shared scratch region
        // above every static panel tile. Long values used to reserve tiles from
        // 0 and overwrite the menu labels and shop captions with digit pixels.
        auto sameRegion = [](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int left, int top,
                             int right, int bottom) {
            for(int y = top; y < bottom; ++y)
                for(int x = left; x < right; ++x)
                    if(a[y * 320 + x] != b[y * 320 + x]) return false;
            return true;
        };
        auto menuParty = [&](bool huge) {
            tt::MenuPresentation party;
            party.frame = 0;
            party.state.page = tt::MenuPage::Root;
            party.state.stage = tt::MenuStage::Overview;
            party.gold = huge ? 4294967295u : 123u;
            party.actors.resize(4);
            for(unsigned i = 0; i < party.actors.size(); ++i) {
                auto& actor = party.actors[i];
                actor.present = true;
                actor.sprite = uint8_t(i + 1);
                actor.level = huge ? 5000 : 1;
                actor.hp = huge ? 123456789 : 10;
                actor.maxHp = huge ? 987654321 : 20;
                actor.mp = huge ? 12345678 : 5;
                actor.maxMp = huge ? 87654321 : 8;
                actor.strength = actor.defense = actor.intelligence = actor.speed = huge ? 999999 : 1;
                actor.remainingXp = huge ? 123456789 : 1;
            }
            return party;
        };
        const auto menuLow = interfaceView.menu(menuParty(false));
        const auto menuHigh = interfaceView.menu(menuParty(true));
        auto wealthyMenu = menuParty(true);
        wealthyMenu.gold = UINT64_MAX;
        require(!sameRegion(menuHigh, interfaceView.menu(wealthyMenu), 56, 184, 112, 200),
                "Menu gold was truncated to its low 32 bits");
        // Panel content is offset by Viewport::left (32) inside the 320px frame.
        require(sameRegion(menuLow, menuHigh, 56, 16, 88, 160), "Packed menu numbers overwrote the root menu labels");
        require(!sameRegion(menuLow, menuHigh, 232, 32, 272, 96), "High-level menu values were not rendered");
        // The packed number background stays transparent: no white plate before
        // the leading digit of the gold value.
        require(sameRegion(menuLow, menuHigh, 56, 192, 62, 200), "Packed numbers painted a white background");
        // A long HP value starts at the label edge and keeps the separator in the
        // middle of the row instead of hugging the value.
        require(!sameRegion(menuLow, menuHigh, 200, 40, 208, 48),
                "Long HP value did not use the space after its label");
        require(sameRegion(menuLow, menuHigh, 232, 40, 240, 48), "HP separator moved away from the row middle");
        auto statusParty = [&](bool huge) {
            auto party = menuParty(huge);
            party.state.page = tt::MenuPage::Status;
            party.state.actor = 0;
            return party;
        };
        const auto statusLow = interfaceView.menu(statusParty(false));
        const auto statusHigh = interfaceView.menu(statusParty(true));
        require(sameRegion(statusLow, statusHigh, 56, 64, 120, 200),
                "Packed menu numbers overwrote the status panel labels");
        require(!sameRegion(statusLow, statusHigh, 200, 56, 272, 152), "Long attribute values were not rendered");
        require(sameRegion(statusLow, statusHigh, 232, 192, 236, 200), "Packed experience painted a white background");

        auto shopView = [&](bool huge) {
            tt::ShopPresentation shop;
            shop.frame = 0;
            shop.state.stage = tt::ShopStage::Items;
            shop.state.row = 1;
            shop.selected = 1;
            shop.gold = huge ? 4294967295u : 123u;
            shop.price = huge ? 999999999u : 10u;
            shop.selectedQuantity = huge ? 999999u : 1u;
            shop.labels = &content.economy().labels();
            shop.actors.resize(9);
            for(auto& actor : shop.actors) {
                actor.present = true;
                actor.sprite = 1;
            }
            tt::ItemDefinition item;
            item.id = 1;
            item.type = tt::ItemType::Medicine;
            item.price = huge ? 999999999u : 10u;
            item.sellPrice = huge ? 123456789u : 5u;
            shop.rows.resize(5, tt::ShopItemRow{ 1, item });
            return shop;
        };
        const auto shopLow = interfaceView.shop(shopView(false));
        const auto shopHigh = interfaceView.shop(shopView(true));
        auto wealthyShop = shopView(true);
        wealthyShop.gold = UINT64_MAX;
        require(!sameRegion(shopHigh, interfaceView.shop(wealthyShop), 208, 16, 264, 32),
                "Shop gold was truncated to its low 32 bits");
        require(sameRegion(shopLow, shopHigh, 56, 16, 104, 32), "Packed shop numbers overwrote the shop captions");
        require(!sameRegion(shopLow, shopHigh, 208, 16, 264, 32), "Long shop gold was not rendered");
        require(sameRegion(shopLow, shopHigh, 208, 24, 214, 32), "Packed shop gold painted a white background");

        // Forge opens a horizontal choice box (合成 / 强化) with spacing between the two options.
        auto forgeChoice = [&](unsigned operation) {
            tt::ShopPresentation shop;
            shop.frame = 0;
            shop.state.stage = tt::ShopStage::ForgeChoice;
            shop.state.forge = true;
            shop.state.operation = operation;
            shop.gold = 123;
            shop.labels = &content.economy().labels();
            return interfaceView.shop(shop);
        };
        const auto chooseSynthesis = forgeChoice(0), chooseUpgrade = forgeChoice(1);
        require(sameRegion(chooseSynthesis, chooseUpgrade, 56, 16, 152, 32),
                "Forge choice changed the top buy/sell/forge bar");
        require(sameRegion(chooseSynthesis, chooseUpgrade, 96, 48, 128, 64),
                "The synthesis label shifted when switching forge choice");
        require(sameRegion(chooseSynthesis, chooseUpgrade, 176, 48, 208, 64),
                "The upgrade label shifted when switching forge choice");
        require(!sameRegion(chooseSynthesis, chooseUpgrade, 80, 48, 96, 64) &&
                    !sameRegion(chooseSynthesis, chooseUpgrade, 160, 48, 176, 64),
                "The forge choice cursor did not move between synthesis and upgrade");
        tt::Inventory tierCatalog(content);
        const auto* bronzeSword = tierCatalog.itemDefinition(50);
        const auto* bronzeSwordOne = tierCatalog.itemDefinition(1050);
        const auto* bronzeSwordThree = tierCatalog.itemDefinition(3050);
        require(bronzeSword && bronzeSwordOne && bronzeSwordThree && bronzeSwordOne->attack == 30 &&
                    bronzeSwordThree->attack == 52,
                "Tiered definitions were not derived for the presentation fixture");
        auto upgradeView = [&](tt::ShopStage stage) {
            tt::ShopPresentation shop;
            shop.frame = 0;
            shop.state.stage = stage;
            shop.state.upgrade = true;
            shop.state.upgradeTier = 3;
            shop.gold = 5000;
            shop.labels = &content.economy().labels();
            shop.upgradeRows.push_back({ 50, *bronzeSword, 1 });
            shop.upgradeRows.push_back({ 1050, *bronzeSwordOne, 0 });
            shop.upgradeCurrent = *bronzeSword;
            shop.upgradeNext = *bronzeSwordOne;
            shop.upgradeDestination = *bronzeSwordThree;
            shop.upgradeQuote = tt::UpgradeQuote{ 50, 0, 1, 350, 0, 350 };
            shop.inheritQuote = tt::UpgradeQuote{ 50, 0, 3, 2774, 1941, 833 };
            shop.donors = { 3050 };
            shop.donor = 3050;
            shop.upgradeAccess = tt::UpgradeAccess{ 4, 1, 1 };
            return interfaceView.shop(shop);
        };
        const auto upgradeList = upgradeView(tt::ShopStage::UpgradeList);
        const auto upgradeMenu = upgradeView(tt::ShopStage::UpgradeMenu);
        const auto upgradeDirect = upgradeView(tt::ShopStage::UpgradeDirect);
        const auto upgradeInherit = upgradeView(tt::ShopStage::UpgradeInherit);
        const auto upgradeOverflow = upgradeView(tt::ShopStage::UpgradeOverflow);
        require(upgradeList.size() == 320 * 224, "The upgrade list did not render a full frame");
        require(!sameRegion(upgradeList, upgradeMenu, 48, 56, 272, 168),
                "The payment menu did not replace the candidate list");
        require(!sameRegion(upgradeMenu, upgradeDirect, 48, 64, 272, 168),
                "The silver preview did not replace the payment menu");
        require(!sameRegion(upgradeDirect, upgradeInherit, 48, 64, 272, 208),
                "The inheritance preview did not replace the silver preview");
        require(!sameRegion(upgradeInherit, upgradeOverflow, 48, 176, 272, 208),
                "The overflow confirmation was not drawn");
        require(sameRegion(upgradeDirect, upgradeInherit, 48, 16, 272, 32),
                "Tier screens changed the action bar or the purse");
        writePpm("test-output/win32-presentation/upgrade-list.ppm", upgradeList);
        writePpm("test-output/win32-presentation/upgrade-inherit.ppm", upgradeInherit);
        writePpm("test-output/win32-presentation/upgrade-overflow.ppm", upgradeOverflow);

        tt::MenuPresentation equipment;
        equipment.state.page = tt::MenuPage::Equipment;
        equipment.state.stage = tt::MenuStage::Overview;
        equipment.state.field = 2;
        equipment.actors.resize(1);
        auto& equipped = equipment.actors[0];
        equipped.present = true;
        equipped.sprite = 1;
        equipped.equipmentItems[2] = 241;
        equipped.equipmentMaxHp[2] = 7;
        equipped.equipmentStats.maxHp = 7;
        const auto withHpBonus = interfaceView.menu(equipment);
        equipped.equipmentMaxHp[2] = 0;
        const auto withoutHpBonus = interfaceView.menu(equipment);
        require(!sameRegion(withHpBonus, withoutHpBonus, 48, 80, 160, 96),
                "Equipment HP bonus was not shown in the effect band");

        auto renderCashPopup = [&](uint64_t amount) {
            tt::TreasurePresentation tp;
            tp.state.stage = tt::TreasureStage::Notice;
            tp.state.reward = tt::Reward{ tt::RewardKind::Cash, 0, amount };
            tp.palette[32 + 9] = 0x2266aa;
            tp.palette[32 + 15] = 0xeeeeee;
            std::vector<uint32_t> pixels(320 * 224, 0);
            const tt::TileAtlas empty;
            interfaceView.treasure(tp, pixels, empty, empty);
            return pixels;
        };
        const auto cash100 = renderCashPopup(100);
        const auto cash800 = renderCashPopup(800);
        const auto cash1000 = renderCashPopup(1000);
        const auto cash100000 = renderCashPopup(100000);
        require(renderCashPopup(10000000) != cash100 && renderCashPopup(UINT64_MAX) != renderCashPopup(UINT32_MAX),
                "Cash popup lost an authored amount outside the preset tiers");
        require(cash100 != cash1000 && cash1000 != cash100000 && cash100 != cash100000,
                "Cash treasure popups rendered identical text for different amounts");
        // 800 opens with its authored money line: the shared "获得" prefix, not digits.
        require(sameRegion(cash800, cash1000, 112, 40, 144, 56) && cash800 != cash1000 &&
                    !sameRegion(cash800, renderCashPopup(700), 112, 40, 144, 56),
                "The 800 cash treasure did not show its authored money line");
        writePpm("test-output/win32-presentation/treasure-cash-800.ppm", cash800);
        writePpm("test-output/win32-presentation/treasure-cash-1000.ppm", cash1000);

        tt::WorldSession world(content);
        world.newGame();
        unsigned frames = 0;
        auto verify = [&] {
            const auto before = world.observe();
            const auto pixels = world.render();
            for(unsigned i = 0; i < 5; ++i)
                require(world.render() == pixels && world.observe() == before, "Repaint changed game state");
            present(surface, pixels, FrameViewport{ 320, 224, 320, 320, false });
            compare(target, pixels, 320, 224, 0, 320, 0, 0, 640, 448, pixelChecks);
            ++frames;
        };
        for(unsigned i = 0; i < 2400; ++i) {
            world.step(i % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
            if(i % 40 == 0) verify();
        }
        require(world.freeToMove(), "Opening never reached field control");
        world.step(tt::InputActions{});
        world.step(tt::InputAction::Menu);
        verify();
        world.step(tt::InputActions{});
        world.step(tt::InputAction::Confirm);
        world.step(tt::InputActions{});
        world.step(tt::InputAction::Confirm);
        verify();
        std::cout << pixelChecks << " SDL pixel checks, " << frames
                  << " game frames; full-frame repaint, clipping, scaling and input mapping passed\n";
    } catch(const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
