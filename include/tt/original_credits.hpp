#pragma once
#include "tt/core/content.hpp"
#include <array>
namespace tt {
class OriginalCredits {
public:
    explicit OriginalCredits(const Content& content);
    bool active=false,terminal=false;
    unsigned phase=0;
    int card=-1;
    std::array<uint16_t,64> palette{},target{};
    void reset();
    void begin();
    void beginEnding();
    void step(uint16_t frame);
    std::vector<uint32_t> render() const;
    Json snapshot() const;
    static uint16_t highlight(uint16_t color);
    static uint16_t approach(uint16_t color,uint16_t target);
private:
    Json definitions;
    std::map<std::string,std::vector<uint8_t>> assets;
    unsigned age=0,steps=0;
};
}
