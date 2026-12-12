#include "tt/render/interface_view.hpp"
#include "interface_plane.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {

class ShopCanvas {
public:
    enum class Caption {Actions,Stock,BuyQuantity,SellQuantity,Total};
    enum class Comparison {Increase,Same,Decrease};

    ShopCanvas(const Content& content, const InterfaceAssets& assets, const std::vector<uint8_t>& base, unsigned frame,
               bool forge = false)
        : plane(content, assets, true, base), shop(assets.shop), numberBank(forge ? 1u : 0u) {
        plane.textFrame = frame;
    }

    void frame(int x,int y,unsigned width,unsigned height){
        plane.frame(column(x),row(y),width/8,height/8);
    }
    void clear(int x,int y,unsigned width,unsigned height){
        plane.clear(column(x),row(y),width/8,height/8);
    }
    void caption(Caption caption,int x,int y){
        const auto& words = shop.maps;
        switch(caption){
        case Caption::Actions:plane.map(words,6,2,column(x),row(y));break;
        case Caption::Stock:plane.map(words,6,2,column(x),row(y),12);break;
        case Caption::BuyQuantity:plane.map(words,8,2,column(x),row(y),40);break;
        case Caption::SellQuantity:plane.map(words,8,2,column(x),row(y),64);break;
        case Caption::Total:plane.map(words,4,2,column(x),row(y),56);break;
        }
    }
    void currency(int x, int y) { plane.map(shop.currency, 1, 2, column(x), row(y)); }
    void minus(int x, int y) { plane.map(plane.menu.minus, 1, 2, column(x), row(y)); }
    void number(uint64_t value, unsigned digits, int right, int y) {
        plane.number(value,digits,column(right),row(y),numberBank);
    }
    void itemIcon(unsigned encodedType,int x,int y){
        const unsigned type=encodedType&15;
        if(type && type <= 12) plane.map(shop.icons, 2, 2, column(x), row(y), (type - 1) * 4);
    }
    void comparison(Comparison result, int x, int y) {
        plane.map(shop.compare, 2, 2, column(x), row(y), static_cast<unsigned>(result) * 4);
    }
    void listName(unsigned item,unsigned visibleRow,int x,int y){
        plane.name(item, shop.listNameTileBase + visibleRow * 16);
        plane.map(shop.listMap, 8, 2, column(x), row(y), visibleRow * 16);
    }
    void quantityName(unsigned item,int x,int y){
        plane.name(item, shop.quantityNameTileBase);
        plane.map(shop.quantityMap, 8, 2, column(x), row(y));
    }
    std::vector<uint32_t> render() const{return plane.render();}
    std::vector<bool> foreground() const{
        std::vector<bool> result(256*224,false);
        for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){
                const auto& cell = plane.front[(y / 8) * 32 + x / 8];
                result[y * 256 + x] = cell.foreground && plane.pixel(cell, x & 7, y & 7);
        }
        return result;
    }
    void portrait(std::vector<uint32_t>& image,const SpriteBank& sprite,const char* name,int x,int y,
                  const std::vector<bool>& foreground)const{
        characterSprite(image,sprite,name,x-32,y,&foreground);
    }
    void text(std::vector<uint32_t>& image, GlyphListView glyphs, int x, int y, bool selectedMaterial = false,
              int right = 280) const {
        panelText(plane.content, image, glyphs, x, y, selectedMaterial ? 0xffdf70 : plane.palette[2], right,
                  plane.textFrame);
    }
    void multiplier(std::vector<uint32_t>& image,int x,int y)const{
        static const std::array<uint32_t, 1> multiplierGlyph{ uint32_t('x') };
        text(image, multiplierGlyph, x, y);
    }
    void cursor(std::vector<uint32_t>& image,int x,int y,unsigned frame,bool blink=true)const{
        plane.cursor(image,x-32,y,frame,blink);
    }
private:
    static int column(int x){return (x-32)/8;}
    static int row(int y){return y/8;}
    Plane plane;
    const ShopInterfaceLayout& shop;
    unsigned numberBank;
};
}
std::vector<uint32_t> InterfaceView::shop(const ShopPresentation& presentation)const{
    const auto& state=presentation.state;
    if(state.forge&&state.stage!=ShopStage::Action)return crafting(presentation);

    using Caption=ShopCanvas::Caption;
    using Comparison=ShopCanvas::Comparison;
    ShopCanvas view(content, *this->assets, shopTiles, presentation.frame);
    view.frame(40,8,120,24);
    view.frame(168,8,104,24);
    view.frame(40,40,232,24);
    view.frame(40,72,168,88);
    view.frame(216,72,56,88);
    view.frame(40,168,232,40);
    view.caption(Caption::Actions,56,16);
    view.caption(Caption::Stock,224,80);
    view.number(presentation.gold,7,256,16);
    view.currency(264,16);

    const auto& rows=presentation.rows;
    const unsigned first=state.first,selected=presentation.selected;
    if(state.stage!=ShopStage::Action){
        for(unsigned row=0;row<5&&first+row<rows.size();++row){
            const auto& item=rows[first+row];
            const auto* info=item.definition?&*item.definition:nullptr;
            const int y=80+16*int(row);
            view.listName(item.item,row,72,y);
            if(!info)continue;
            view.itemIcon(info->shopIcon(),56,y);
            view.number(state.sell?info->sellPrice.value_or(0):info->price,5,184,y);
            view.currency(192,y);
        }
        view.number(selected?presentation.selectedQuantity:0,5,264,96);
    }
    if(state.stage==ShopStage::Quantity){
        const auto price = presentation.price;
        view.clear(56,80,144,80);
        view.quantityName(selected,72,80);
        view.itemIcon(presentation.selectedDefinition?presentation.selectedDefinition->shopIcon():0,56,80);
        view.caption(state.sell?Caption::SellQuantity:Caption::BuyQuantity,56,104);
        view.caption(Caption::Total,56,128);
        view.number(price,5,184,80);
        view.number(state.quantity,2,192,104);
        if(const auto total = tradeTotal(price, state.quantity))
            view.number(*total, 7, 184, 128);
        else
            for(int x = 136; x <= 184; x += 8) view.minus(x, 128);
        view.currency(192,80);
        view.currency(192,128);
    }

    std::vector<unsigned> actors;
    actors.reserve(presentation.actors.size());
    for(const auto& actor : presentation.actors) actors.push_back(actor.sprite);
    const unsigned spacing = imageSpacing(actors, false);
    for(unsigned i=0;i<actors.size();++i){
        const auto& actor=presentation.actors[i];
        if(actor.comparison){
            const Comparison mark=*actor.comparison==ShopComparison::Increase?Comparison::Increase:
                *actor.comparison==ShopComparison::Decrease?Comparison::Decrease:Comparison::Same;
            view.comparison(mark,48+i*spacing,192);
        }
    }
    auto image=view.render();
    const auto foreground=view.foreground();
    for(unsigned i=0;i<actors.size();++i){
        const bool alternate=presentation.actors[i].highlighted&&((presentation.frame&15)>7);
        if(const auto* sprite=imagesForWorld(actors[i]))
            view.portrait(image,*sprite,alternate?"shop_second":"shop_first",
                          48+i*spacing,176-(alternate?4:0),foreground);
    }
    const auto& labels = *presentation.labels;
    view.text(image, labels.forge, 120, 16);
    view.text(image, labels.cost, 176, 16);
    view.cursor(image,state.forge?104:state.sell?72:40,16,presentation.frame,state.stage==ShopStage::Action);
    if(state.stage==ShopStage::Items)view.cursor(image,40,80+16*int(state.row-first),presentation.frame);
    return image;
}
std::vector<uint32_t> InterfaceView::crafting(const ShopPresentation& presentation)const{
    const auto& state=presentation.state;
    const auto& labels = *presentation.labels;
    const auto& first=presentation.firstMaterials;
    const auto& second=presentation.secondMaterials;
    const auto* recipe=presentation.recipe?&*presentation.recipe:nullptr;
    ShopCanvas view(content, *this->assets, shopTiles, presentation.frame, true);
    view.frame(40,8,112,120);
    view.frame(160,8,112,120);
    view.frame(40,128,232,64);
    view.frame(40,192,232,32);
    for(unsigned i=state.first;i<first.size()&&i<state.first+5;++i)
        view.number(presentation.firstQuantities[i],3,136,40+int(i-state.first)*16);
    for(unsigned i=state.secondFirst;i<second.size()&&i<state.secondFirst+5;++i)
        view.number(presentation.secondQuantities[i],3,264,40+int(i-state.secondFirst)*16);
    if(state.firstMaterial&&state.secondMaterial){
        view.number(recipe?recipe->product.quantity:2,2,200,136);
        if(recipe&&presentation.recipeProduct){
            const auto& prod=*presentation.recipeProduct;
            view.number(prod.attack, 2, 88, 168);
            view.number(prod.defense, 3, 144, 168);
            view.number(uint64_t(std::abs(int64_t(prod.intelligence))), 2, 200, 168);
            view.number(uint64_t(std::abs(int64_t(prod.speed))), 2, 264, 168);
            if(prod.intelligence<0)view.minus(184,168);
            if(prod.speed<0)view.minus(240,168);
            if(state.stage==ShopStage::CraftConfirm)view.number(recipe->gold,5,152,200);
        }
    }

    auto image=view.render();
    const auto text = [&](GlyphListView glyphs, int x, int y) { view.text(image, glyphs, x, y); };
    text(labels.materialOne, 48, 16);
    text(labels.materialTwo, 168, 16);
    const auto& names=this->assets->itemNames;
    for(unsigned i=state.first;i<first.size()&&i<state.first+5;++i)
        view.text(image, names.at(first[i]), 48, 40 + int(i - state.first) * 16, state.firstMaterial == first[i], 120);
    for(unsigned i=state.secondFirst;i<second.size()&&i<state.secondFirst+5;++i)
        view.text(image, names.at(second[i]), 168, 40 + int(i - state.secondFirst) * 16,
                  state.secondMaterial == second[i], 248);
    if(state.stage==ShopStage::Items)view.cursor(image,32,40+int(state.row-state.first)*16,presentation.frame);
    if(state.stage==ShopStage::CraftSecond)view.cursor(image,152,40+int(state.secondRow-state.secondFirst)*16,presentation.frame);
    if(state.firstMaterial&&state.secondMaterial){
        const unsigned product=recipe?recipe->product.item:12;
        text(labels.result, 48, 136);
        view.text(image, names.at(product), 104, 136, false, 176);
        view.multiplier(image,176,136);
        view.text(image, this->assets->itemDescriptions.at(product), 48, 152, false, 272);
        if(recipe){
            text(labels.attack, 48, 168);
            text(labels.defense, 96, 168);
            text(labels.intelligence, 160, 168);
            text(labels.speed, 216, 168);
        }
    }
    if(state.stage == ShopStage::CraftNotice)
        text(labels.notice(state.notice), 48, 200);
    else if(state.stage == ShopStage::CraftConfirm) {
        text(labels.execute, 64, 200);
        text(labels.cancel, 184, 200);
        view.cursor(image, state.operation ? 168 : 48, 200, presentation.frame);
    } else
        text(labels.craftHint, 48, 200);
    return image;
}
}
