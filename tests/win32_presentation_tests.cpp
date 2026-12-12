#include "../src/platform/win32_client_surface.hpp"
#include "../src/render/interface_ending_overlay.hpp"
#include <fstream>
#include <iostream>
#include <memory>
#include "tt/render/interface_view.hpp"
#include "tt/world/session.hpp"

namespace {
void require(bool ok, const char* message) {
    if(!ok) throw std::runtime_error(message);
}
struct Dib {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    uint32_t* pixels = nullptr;
    Dib(int width, int height) {
        dc = CreateCompatibleDC(nullptr);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
        require(dc && bitmap, "Cannot allocate test DIB");
        previous = SelectObject(dc, bitmap);
    }
    ~Dib() {
        SelectObject(dc, previous);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
};
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "usage: presentation_tests content");
        Dib target(1400, 1000), canvas(1280, 860);
        std::vector<uint32_t> native(320 * 224);
        for(int y = 0; y < 224; ++y)
            for(int x = 0; x < 320; ++x) native[y * 320 + x] = 0x010000u | unsigned(y << 8) | unsigned(x % 255 + 1);
        Win32ClientSurface surface;
        unsigned pixelChecks = 0;
        const int sizes[][2] = { { 320, 224 }, { 640, 448 }, { 1280, 896 } };
        for(const auto& size : sizes) {
            int width = size[0], height = size[1], scale = std::max(1, std::min(width / 320, height / 224));
            int left = (width - 320 * scale) / 2, top = (height - 224 * scale) / 2;
            surface.present(target.dc, width, height, canvas.dc, 1280, 860, &native);
            GdiFlush();
            for(int y = 0; y < height; ++y)
                for(int x = 0; x < width; ++x) {
                    uint32_t expected = 0;
                    if(x >= left && x < left + 320 * scale && y >= top && y < top + 224 * scale)
                        expected = native[(y - top) / scale * 320 + (x - left) / scale];
                    require((target.pixels[y * 1400 + x] & 0xffffff) == expected,
                            "Native pixels, centering or black borders changed");
                    ++pixelChecks;
                }
        }
        // The whole client area is drawn at independent horizontal and vertical scales.
        const int stretched[][2] = { { 1280, 860 }, { 1305, 881 }, { 641, 800 }, { 200, 100 } };
        const std::vector<uint32_t> solid(320 * 224, 0x010203);
        for(const auto& [width, height] : stretched) {
            surface.present(target.dc, width, height, canvas.dc, 1280, 860, &solid);
            GdiFlush();
            for(int y = 0; y < height; ++y)
                for(int x = 0; x < width; ++x) {
                    require((target.pixels[y * 1400 + x] & 0xffffff) == 0x010203u,
                            "Frame did not fill the client area");
                    ++pixelChecks;
                }
            int x = width / 2, y = height / 2;
            require(clientToGame(x, y, width, height) && x >= 159 && x <= 160 && y >= 111 && y <= 112,
                    "Center click mapped incorrectly");
            x = 0;
            y = 0;
            require(clientToGame(x, y, width, height) && x == 0 && y == 0, "Top left click mapped incorrectly");
            x = width;
            y = 0;
            require(!clientToGame(x, y, width, height), "Click outside the client area was accepted");
        }
        // A centered menu plane fills the same client area without its source padding.
        surface.present(target.dc, 512, 448, canvas.dc, 1280, 860, &native, 256);
        GdiFlush();
        for(int y = 0; y < 448; ++y)
            for(int x = 0; x < 512; ++x) {
                require((target.pixels[y * 1400 + x] & 0xffffff) == native[(y / 2) * 320 + x / 2 + 32],
                        "Menu plane did not fill the client area");
                ++pixelChecks;
            }
        // A clipped repaint must only replace the invalid region, with the same
        // completed frame as a full repaint, including its letterbox pixels.
        GdiFlush();
        std::fill(target.pixels, target.pixels + 1400 * 1000, 0xabcdef);
        IntersectClipRect(target.dc, 20, 30, 140, 150);
        surface.present(target.dc, 640, 448, canvas.dc, 1280, 860, &native);
        GdiFlush();
        for(int y = 0; y < 448; ++y)
            for(int x = 0; x < 640; ++x) {
                uint32_t expected = x >= 20 && x < 140 && y >= 30 && y < 150 ? native[y / 2 * 320 + x / 2] : 0xabcdef;
                require((target.pixels[y * 1400 + x] & 0xffffff) == expected,
                        "Partial repaint corrupted another region");
                ++pixelChecks;
            }
        SelectClipRgn(target.dc, nullptr);
        std::fill(canvas.pixels, canvas.pixels + 1280 * 860, 0x2468ac);
        surface.present(target.dc, 1300, 880, canvas.dc, 1280, 860, nullptr);
        GdiFlush();
        require((target.pixels[10 * 1400 + 10] & 0xffffff) == 0x2468ac && (target.pixels[0] & 0xffffff) == 0x2468ac,
                "Development canvas did not fill the client area");
        // Reallocation and repeated presents must not leak GDI objects.
        DWORD handles = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        for(unsigned i = 0; i < 200; ++i)
            surface.present(target.dc, 640 + int(i % 2), 448, canvas.dc, 1280, 860, &native);
        GdiFlush();
        require(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) == handles,
                "Back buffer resize leaked GDI objects");
        surface.present(target.dc, 0, 0, canvas.dc, 1280, 860, &native);
        tt::Content content(tt::fs::u8path(argv[1]));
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
        require(!interfaceAssets->characterPresentations.empty() &&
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

        auto renderCashPopup = [&](unsigned amount) {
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
        const auto cash1000 = renderCashPopup(1000);
        const auto cash100000 = renderCashPopup(100000);
        require(cash100 != cash1000 && cash1000 != cash100000 && cash100 != cash100000,
                "Cash treasure popups rendered identical text for different amounts");

        tt::WorldSession world(content);
        world.newGame();
        unsigned frames = 0;
        auto verify = [&] {
            const auto before = world.observe();
            const auto pixels = world.render();
            for(unsigned i = 0; i < 5; ++i)
                require(world.render() == pixels && world.observe() == before, "Repaint changed game state");
            surface.present(target.dc, 640, 448, canvas.dc, 1280, 860, &pixels);
            GdiFlush();
            for(unsigned y = 0; y < 448; ++y)
                for(unsigned x = 0; x < 640; ++x) {
                    require((target.pixels[y * 1400 + x] & 0xffffff) == pixels[(y / 2) * 320 + x / 2],
                            "Game frame lost pixels at presentation");
                    ++pixelChecks;
                }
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
        std::cout << pixelChecks << " GDI pixel checks, " << frames
                  << " game frames; clipped repaint, full-window scaling and GDI resource reuse passed\n";
    } catch(const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
