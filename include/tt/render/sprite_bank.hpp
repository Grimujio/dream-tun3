#pragma once
#include "tt/original_character_resources.hpp"

namespace tt {
// The only runtime character image format. Source tiles/palettes never enter this decoder.
class SpriteBank {
public:
    SpriteBank(const OriginalCharacterResources& resources,const std::string& descriptor);
    const Json& document()const{return *definition;}
    const Json& frame(const std::string& key)const{return definition->at("frames").at(key);}
    uint32_t rgba(const Json& part,unsigned x,unsigned y)const;
    uint16_t binding(const Json& part,unsigned x,unsigned y)const;
    uint32_t color(const Json& part,unsigned x,unsigned y,const std::vector<uint32_t>& dynamic,int brightness=0)const;
    static uint32_t blend(uint32_t background,uint32_t foreground,unsigned alpha);
private:
    std::shared_ptr<const Json> definition;
    std::shared_ptr<const std::string> pixels,bindings;
};
}
