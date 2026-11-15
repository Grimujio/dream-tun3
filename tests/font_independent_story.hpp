#pragma once
#include "tt/core/content.hpp"

namespace tt::test {
// Compare story behavior across text encodings. Character count and every
// non-font control, speaker, callback, condition and action remain significant.
inline Json fontIndependentStory(const Json& value){
    if(value.is_object()){
        auto result=Json::object();
        for(const auto& row:value.items())result[row.key()]=fontIndependentStory(row.value());
        return result;
    }
    if(value.is_array()){
        auto result=Json::array();
        for(const auto& row:value){
            if(row.is_object()&&row.contains("type")){
                const auto type=row.at("type");
                if(type=="font_page")continue;
                if(type=="glyph"||type=="authored_glyph"){result.push_back({{"type","character"}});continue;}
            }
            result.push_back(fontIndependentStory(row));
        }
        return result;
    }
    return value;
}
inline Json storyContentContract(Json program){
    program=fontIndependentStory(program);program.erase("schema");program.erase("compatibility");
    for(auto& hook:program["hooks"])hook.erase("anchor");
    return program;
}
}
