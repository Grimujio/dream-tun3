#include "tt/core/content.hpp"
#include <cctype>
#include <stdexcept>

namespace tt {
const Json& Content::dialogueGlyphRows(unsigned id)const{
    if(id<0x10000||!authoredGlyphs.contains(std::to_string(id)))throw std::runtime_error("Dialogue glyph outside available font");
    return authoredGlyphs.at(std::to_string(id));
}

void Content::loadFontGlyphs(const Json& pack){
    if(!pack.is_object()||pack.size()!=2||!pack.contains("schema")||!pack.contains("glyphs")
        ||pack.at("schema")!=1)throw std::runtime_error("Invalid font resource schema");
    const auto& glyphs=pack.at("glyphs");
    if(!glyphs.is_object()||glyphs.size()>65536)throw std::runtime_error("Invalid font glyph bank");
    auto candidate=authoredGlyphs;
    for(const auto& entry:glyphs.items()){
        unsigned long id=0;size_t used=0;
        try{id=std::stoul(entry.key(),&used);}catch(...){throw std::runtime_error("Invalid font glyph ID");}
        if(used!=entry.key().size()||std::to_string(id)!=entry.key()||id<0x10000||id>0x11ffff
            ||(id>=0x1d800&&id<=0x1dfff))throw std::runtime_error("Invalid Unicode scalar in font");
        const auto& rows=entry.value();
        if(!rows.is_array()||rows.size()!=16)throw std::runtime_error("Font glyph needs sixteen rows");
        for(const auto& row:rows){
            if(!row.is_string())throw std::runtime_error("Font row must be hexadecimal text");
            const auto& pixels=row.get_ref<const std::string&>();
            if(pixels.size()!=4)throw std::runtime_error("Font row needs four hex digits");
            for(unsigned char c:pixels)if(!std::isxdigit(c))throw std::runtime_error("Invalid font row hex digit");
        }
        if(candidate.contains(entry.key())&&candidate.at(entry.key())!=rows)
            throw std::runtime_error("Conflicting font glyph: "+entry.key());
        candidate[entry.key()]=rows;
    }
    authoredGlyphs=std::move(candidate);
}
}
