#pragma once
#include "tt/core/content.hpp"
#include "tt/core/overlay_kind.hpp"
#include <vector>

namespace tt {
OverlayKind overlayKind(const Json& value);
class SceneOverlay {
public:
    static SceneOverlay place(OverlayKind kind,int actorX,int actorY);
    static SceneOverlay fromSnapshot(const Json& state);
    OverlayKind kind() const {return effect;}
    int x() const {return originX;}
    int y() const {return originY;}
    unsigned rows() const;
    // The image name inside the overlay sprite bank.
    const char* image() const;
    Json snapshot() const;
private:
    SceneOverlay(OverlayKind kind,int x,int y);
    OverlayKind effect;
    int originX,originY;
};
}
