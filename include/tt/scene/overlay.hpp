#pragma once
#include "tt/core/content.hpp"
#include <vector>

namespace tt {
enum class OverlayKind {Door,Exit};
OverlayKind overlayKind(const Json& value);
const char* overlayFile(OverlayKind kind);
class SceneOverlay {
public:
    static SceneOverlay place(OverlayKind kind,int actorX,int actorY,std::vector<uint8_t> art);
    static SceneOverlay fromSnapshot(const Json& state,std::vector<uint8_t> art);
    int x() const {return originX;}
    int y() const {return originY;}
    unsigned rows() const;
    const std::vector<uint8_t>& art() const {return graphics;}
    Json snapshot() const;
private:
    SceneOverlay(OverlayKind kind,int x,int y,std::vector<uint8_t> art);
    OverlayKind kind;
    int originX,originY;
    std::vector<uint8_t> graphics;
};
}
