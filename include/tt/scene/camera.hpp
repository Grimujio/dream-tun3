#pragma once
#include "tt/core/content.hpp"
#include <optional>

namespace tt {
enum class CameraDirection {North,South,West,East};
class SceneCamera {
public:
    int x() const {return pixelX;}
    int y() const {return pixelY;}
    int targetCellX() const;
    int targetCellY() const;
    unsigned speed() const {return pace;}
    bool moving() const {return scroll.has_value();}
    bool panning() const {return pan.has_value();}
    bool busy() const {return moving()||panning();}
    int64_t verticalScroll() const { return int64_t(pixelY) - verticalOrigin; }
    void reset(int x,int y);
    void resetVerticalOrigin(){verticalOrigin=pixelY;}
    void setSpeed(unsigned speed);
    void beginScroll(CameraDirection direction);
    void step(uint32_t frame);
    void panTo(int x,int y,unsigned speed,bool asynchronous);
    bool awaitPan();
    // Returns true only when a synchronous pan releases its waiting event.
    bool advancePan();
    Json snapshot() const;
    void restore(const Json& state);
private:
    struct Pan {int x,y;bool asynchronous;};
    int pixelX=0,pixelY=0,verticalOrigin=0;
    unsigned pace=2;
    std::optional<CameraDirection> scroll;
    std::optional<Pan> pan;
    unsigned remainingPixels() const;
};
}
