#include "tt/core/resource_bundle.hpp"
#include <cctype>
#include <stdexcept>

namespace tt {
const GlyphBitmap& Content::dialogueGlyph(unsigned id)const{
    const auto glyph=fontGlyphs->find(id);
    if(glyph==fontGlyphs->end())throw std::runtime_error("font_glyphs.json: missing glyph "+std::to_string(id));
    return glyph->second;
}

void Content::readFontGlyphs(const ResourceBundle& resources){
    const auto document=resources.jsonDocument("font_glyphs.json");
    const auto& pack=*document;
    if(!pack.is_object()||pack.size()!=2||!pack.contains("schema")||!pack.contains("glyphs")
        ||!pack.at("schema").is_number_integer()||pack.at("schema")!=1)throw std::runtime_error("font_glyphs.json: invalid font resource schema");
    const auto& glyphs=pack.at("glyphs");
    if(!glyphs.is_object()||glyphs.size()>65536)throw std::runtime_error("font_glyphs.json: invalid font glyph bank");
    auto decoded=std::make_shared<std::unordered_map<unsigned,GlyphBitmap>>();
    for(const auto& entry:glyphs.items()){
        unsigned long id=0;size_t used=0;
        try{id=std::stoul(entry.key(),&used);}catch(...){throw std::runtime_error("font_glyphs.json: invalid font glyph ID");}
        if(used != entry.key().size() || std::to_string(id) != entry.key() || id < 1 || id > 0x10ffff ||
           (id >= 0xd800 && id <= 0xdfff))
            throw std::runtime_error("font_glyphs.json: invalid Unicode scalar in font");
        const auto& rows=entry.value();
        if(!rows.is_array()||rows.size()!=16)throw std::runtime_error("font_glyphs.json: glyph needs sixteen rows");
        GlyphBitmap bitmap{};
        for(size_t row=0;row<16;++row){
            const auto& value=rows.at(row);
            if(!value.is_string())throw std::runtime_error("font_glyphs.json: glyph row must be hexadecimal text");
            const auto& pixels=value.get_ref<const std::string&>();
            if(pixels.size()!=4)throw std::runtime_error("font_glyphs.json: glyph row needs four hex digits");
            for(unsigned char c:pixels)if(!std::isxdigit(c))throw std::runtime_error("font_glyphs.json: invalid font row hex digit");
            bitmap[row]=uint16_t(std::stoul(pixels,nullptr,16));
        }
        decoded->emplace(unsigned(id),bitmap);
    }
    fontGlyphs=std::move(decoded);
}
}
