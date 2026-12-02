#include "tt/render/sprite_bank.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>

namespace tt {
SpriteBank::SpriteBank(const OriginalCharacterResources& resources,const std::string& descriptor)
    :definition(resources.json(descriptor)){
    if(definition->at("schema")!=1||definition->at("format")!="rgba8"||!definition->at("frames").is_object()||definition->at("frames").empty())
        throw std::runtime_error("Invalid RGBA sprite descriptor");
    const auto read=[&](const std::string& file){
        auto data=resources.bytes(file);
        if(data->size()>64*1024*1024)throw std::runtime_error("Invalid RGBA sprite asset size");
        return data;
    };
    pixels=read(definition->at("pixels"));
    if(definition->contains("bindings")){
        bindings=read(definition->at("bindings"));
        if(pixels->size()%4||bindings->size()!=pixels->size()/2)throw std::runtime_error("RGBA sprite binding size mismatch");
    }else if(pixels->size()%4)throw std::runtime_error("RGBA sprite pixel size mismatch");
    for(const auto& entry:definition->at("frames").items()){
        const auto& frame=entry.value();
        const auto& parts=frame.at("parts");if(!parts.is_array()||parts.empty()||parts.size()>80)throw std::runtime_error("Invalid RGBA sprite parts");
        SpriteFrame parsed;
        for(const auto& part:parts){
            const auto width=json_checks::bounded(part.at("width"),512),height=json_checks::bounded(part.at("height"),512);
            const auto offset=json_checks::bounded(part.at("offset"),pixels->size()/4);
            if(!width||!height||offset+width*height>pixels->size()/4)throw std::runtime_error("RGBA sprite image outside bank");
            if(!json_checks::bounded(part.at("cost"),80))throw std::runtime_error("Invalid sprite publication cost");
            part.at("x").get<int>();part.at("y").get<int>();
            if(!part.at("priority").is_boolean()||!part.at("wrap").is_boolean())throw std::runtime_error("Invalid RGBA sprite geometry");
            parsed.parts.push_back({part.at("x").get<int>(),part.at("y").get<int>(),uint16_t(width),uint16_t(height),
                                    uint32_t(offset),uint8_t(part.at("cost").get<unsigned>()),
                                    part.at("priority").get<bool>(),part.at("wrap").get<bool>()});
        }
        if(frame.contains("size")){
            const auto& size=frame.at("size");
            if(!size.is_array()||size.size()!=2)throw std::runtime_error("Invalid RGBA sprite size");
            parsed.width=uint16_t(json_checks::bounded(size.at(0),65535));
            parsed.height=uint16_t(json_checks::bounded(size.at(1),65535));
            if(!parsed.width||!parsed.height)throw std::runtime_error("Invalid RGBA sprite size");
        }
        parsedFrames.emplace(entry.key(),std::move(parsed));
    }
}
uint32_t SpriteBank::rgba(const SpritePart& part,unsigned x,unsigned y)const{
    const size_t at=(size_t(part.offset)+y*part.width+x)*4;
    const auto channel=[&](size_t offset){return uint32_t(uint8_t(pixels->at(at+offset)));};
    return (channel(3)<<24)|(channel(0)<<16)|(channel(1)<<8)|channel(2);
}
uint16_t SpriteBank::binding(const SpritePart& part,unsigned x,unsigned y)const{
    if(isPureRgba())return 1023;
    const size_t at=(size_t(part.offset)+y*part.width+x)*2;
    return uint16_t((unsigned(uint8_t(bindings->at(at)))<<8)|uint8_t(bindings->at(at+1)));
}
uint32_t SpriteBank::color(const SpritePart& part,unsigned x,unsigned y,const std::vector<uint32_t>& dynamic,int brightness)const{
    auto value=rgba(part,x,y);const unsigned role=binding(part,x,y)&1023;
    if(isPureRgba())return gradeRgbBrightness(value&0xffffff,brightness);
    if(role<dynamic.size())return dynamic[role];
    return gradeRgbBrightness(value&0xffffff,brightness);
}
}
