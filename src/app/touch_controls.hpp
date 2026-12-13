#pragma once
#include "tt/app/keyboard.hpp"
#include "tt/core/input.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

// Multi-touch virtual gamepad for Android (landscape layout: D-pad bottom-left, A/B/Menu bottom-right).
class TouchControls {
    struct Finger {
        float x = 0.0f, y = 0.0f;
    };
    struct Button {
        float cx, cy, r;
        tt::InputAction action;
        tt::KeyAction keyAction;
        uint8_t cr, cg, cb;
    };

    std::unordered_map<SDL_FingerID, Finger> fingers;
    tt::InputActions previousHeld{};
    bool previousMute = false;

    static constexpr float dpadCx = 0.135f;
    static constexpr float dpadCy = 0.72f;
    static constexpr float dpadOuter = 0.135f;
    static constexpr float dpadDead = 0.024f;

    static constexpr Button buttons[] = {
        { 0.885f, 0.74f, 0.068f, tt::InputAction::Confirm, tt::KeyAction::Confirm, 80, 210, 110 },
        { 0.775f, 0.83f, 0.062f, tt::InputAction::Cancel, tt::KeyAction::Cancel, 220, 90, 90 },
        { 0.885f, 0.54f, 0.056f, tt::InputAction::Menu, tt::KeyAction::Menu, 90, 150, 235 },
        { 0.925f, 0.13f, 0.046f, tt::InputAction::WorldMap, tt::KeyAction::WorldMap, 220, 185, 80 },
    };
    static constexpr float muteCx = 0.065f, muteCy = 0.13f, muteR = 0.044f;

    static float aspectDistSq(float x0, float y0, float x1, float y1, float aspect) {
        const float dx = (x0 - x1) * aspect;
        const float dy = y0 - y1;
        return dx * dx + dy * dy;
    }

public:
    bool handleEvent(const SDL_Event& event) {
        if(event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_MOTION) {
            fingers[event.tfinger.fingerID] = { event.tfinger.x, event.tfinger.y };
            return true;
        }
        if(event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED) {
            fingers.erase(event.tfinger.fingerID);
            return true;
        }
        return false;
    }

    void clear() {
        fingers.clear();
        previousHeld = {};
        previousMute = false;
    }

    tt::InputActions sample(int screenW, int screenH, std::vector<tt::KeyAction>& pressedKeys) {
        const float aspect = screenH > 0 ? float(screenW) / float(screenH) : 16.0f / 9.0f;
        tt::InputActions held{};
        bool muteHeld = false;
        for(const auto& [id, f] : fingers) {
            const float dx = (f.x - dpadCx) * aspect;
            const float dy = f.y - dpadCy;
            const float dist = std::sqrt(dx * dx + dy * dy);
            if(dist <= dpadOuter * 1.45f && dist >= dpadDead) {
                const float ax = std::abs(dx), ay = std::abs(dy);
                if(ax >= ay * 0.45f) held |= (dx < 0.0f ? tt::InputAction::West : tt::InputAction::East);
                if(ay >= ax * 0.45f) held |= (dy < 0.0f ? tt::InputAction::North : tt::InputAction::South);
                continue;
            }
            for(const auto& b : buttons) {
                if(aspectDistSq(f.x, f.y, b.cx, b.cy, aspect) <= (b.r * 1.25f) * (b.r * 1.25f)) held |= b.action;
            }
            if(aspectDistSq(f.x, f.y, muteCx, muteCy, aspect) <= (muteR * 1.3f) * (muteR * 1.3f)) muteHeld = true;
        }
        const auto checkEdge = [&](tt::InputAction act, tt::KeyAction key) {
            if(held.has(act) && !previousHeld.has(act)) pressedKeys.push_back(key);
        };
        checkEdge(tt::InputAction::North, tt::KeyAction::North);
        checkEdge(tt::InputAction::South, tt::KeyAction::South);
        checkEdge(tt::InputAction::Confirm, tt::KeyAction::Confirm);
        checkEdge(tt::InputAction::Cancel, tt::KeyAction::Cancel);
        checkEdge(tt::InputAction::Menu, tt::KeyAction::Menu);
        if(muteHeld && !previousMute) pressedKeys.push_back(tt::KeyAction::Mute);
        previousHeld = held;
        previousMute = muteHeld;
        return held;
    }

    void render(SDL_Renderer* renderer, int outW, int outH) const {
        if(!renderer || outW <= 0 || outH <= 0) return;
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const float h = float(outH);
        const float cx = dpadCx * float(outW);
        const float cy = dpadCy * h;
        const float arm = dpadOuter * h;
        const float thick = arm * 0.44f;

        auto drawPadArm = [&](float rx, float ry, float rw, float rh, bool active) {
            SDL_FRect rect{ rx, ry, rw, rh };
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, active ? 130 : 52);
            SDL_RenderFillRect(renderer, &rect);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, active ? 210 : 110);
            SDL_RenderRect(renderer, &rect);
        };
        // D-pad cross arms
        drawPadArm(cx - thick * 0.5f, cy - arm, thick, arm - thick * 0.5f, previousHeld.has(tt::InputAction::North));
        drawPadArm(cx - thick * 0.5f, cy + thick * 0.5f, thick, arm - thick * 0.5f,
                   previousHeld.has(tt::InputAction::South));
        drawPadArm(cx - arm, cy - thick * 0.5f, arm - thick * 0.5f, thick, previousHeld.has(tt::InputAction::West));
        drawPadArm(cx + thick * 0.5f, cy - thick * 0.5f, arm - thick * 0.5f, thick,
                   previousHeld.has(tt::InputAction::East));
        // Center square
        SDL_FRect center{ cx - thick * 0.5f, cy - thick * 0.5f, thick, thick };
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 40);
        SDL_RenderFillRect(renderer, &center);

        // Action buttons
        for(const auto& b : buttons) {
            const float bx = b.cx * float(outW);
            const float by = b.cy * h;
            const float br = b.r * h;
            const bool active = previousHeld.has(b.action);
            SDL_FRect rect{ bx - br, by - br, br * 2.0f, br * 2.0f };
            SDL_SetRenderDrawColor(renderer, b.cr, b.cg, b.cb, active ? 165 : 72);
            SDL_RenderFillRect(renderer, &rect);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, active ? 230 : 135);
            SDL_RenderRect(renderer, &rect);
        }
        // Mute toggle (top-left)
        const float mx = muteCx * float(outW), my = muteCy * h, mr = muteR * h;
        SDL_FRect mrect{ mx - mr, my - mr, mr * 2.0f, mr * 2.0f };
        SDL_SetRenderDrawColor(renderer, 200, 200, 200, previousMute ? 150 : 48);
        SDL_RenderFillRect(renderer, &mrect);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 115);
        SDL_RenderRect(renderer, &mrect);
    }
};
