#include "tt/core/resource_bundle.hpp"
#include <cctype>
#include <stdexcept>

namespace tt {
const Json& Content::dialogueGlyphRows(unsigned id)const{
    const auto glyph=fontGlyphs->find(std::to_string(id));
    if(glyph==fontGlyphs->end())throw std::runtime_error("font_glyphs.json: missing glyph "+std::to_string(id));
    return *glyph;
}

void Content::readFontGlyphs(const ResourceBundle& resources){
    const auto document=resources.jsonDocument("font_glyphs.json");
    const auto& pack=*document;
    if(!pack.is_object()||pack.size()!=2||!pack.contains("schema")||!pack.contains("glyphs")
        ||!pack.at("schema").is_number_integer()||pack.at("schema")!=1)throw std::runtime_error("font_glyphs.json: invalid font resource schema");
    const auto& glyphs=pack.at("glyphs");
    if(!glyphs.is_object()||glyphs.size()>65536)throw std::runtime_error("font_glyphs.json: invalid font glyph bank");
    for(const auto& entry:glyphs.items()){
        unsigned long id=0;size_t used=0;
        try{id=std::stoul(entry.key(),&used);}catch(...){throw std::runtime_error("font_glyphs.json: invalid font glyph ID");}
        if(used!=entry.key().size()||std::to_string(id)!=entry.key()||id<0x10000||id>0x11ffff
            ||(id>=0x1d800&&id<=0x1dfff))throw std::runtime_error("font_glyphs.json: invalid Unicode scalar in font");
        const auto& rows=entry.value();
        if(!rows.is_array()||rows.size()!=16)throw std::runtime_error("font_glyphs.json: glyph needs sixteen rows");
        for(const auto& row:rows){
            if(!row.is_string())throw std::runtime_error("font_glyphs.json: glyph row must be hexadecimal text");
            const auto& pixels=row.get_ref<const std::string&>();
            if(pixels.size()!=4)throw std::runtime_error("font_glyphs.json: glyph row needs four hex digits");
            for(unsigned char c:pixels)if(!std::isxdigit(c))throw std::runtime_error("font_glyphs.json: invalid font row hex digit");
        }
    }
    fontGlyphs=std::shared_ptr<const Json>(document,&glyphs);
}
}
