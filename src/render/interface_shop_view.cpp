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
    void levelBadge(unsigned tier, int x, int y) { plane.levelBadge(tier, column(x), row(y), numberBank); }
    bool isUpgradeableEquipment(unsigned id) const { return plane.isUpgradeableEquipment(id); }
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
    void utf8(std::vector<uint32_t>& image, const std::string& text, int x, int y, int right = 280) const {
        panelUtf8Line(plane.content, image, text, x, y, right, plane.palette[2]);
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
    if(state.forge && state.stage != ShopStage::Action && state.stage != ShopStage::ForgeChoice)
        return crafting(presentation);
    if(state.upgrade && state.stage != ShopStage::Action && state.stage != ShopStage::ForgeChoice)
        return upgrading(presentation);

    using Caption=ShopCanvas::Caption;
    using Comparison=ShopCanvas::Comparison;
    ShopCanvas view(content, *this->assets, shopTiles, presentation.frame);
    view.frame(40, 8, 120, 24);
    view.frame(168, 8, 104, 24);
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
    if(state.stage != ShopStage::Action && state.stage != ShopStage::ForgeChoice) {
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
        if(view.isUpgradeableEquipment(selected)) view.levelBadge(equipmentTier(selected), 224, 128);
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
    view.cursor(image,
                state.forge  ? 104
                : state.sell ? 72
                             : 40,
                16, presentation.frame, state.stage == ShopStage::Action);
    if(state.stage == ShopStage::ForgeChoice) {
        view.utf8(image, "合成", 96, 48);
        view.utf8(image, "强化", 176, 48);
        view.cursor(image, state.operation ? 160 : 80, 48, presentation.frame);
    }
    if(state.stage==ShopStage::Items)view.cursor(image,40,80+16*int(state.row-first),presentation.frame);
    return image;
}
// Silver tier screens: the candidate list, then the two ways to pay for a tier.
std::vector<uint32_t> InterfaceView::upgrading(const ShopPresentation& presentation) const {
    const auto& state = presentation.state;
    using Caption = ShopCanvas::Caption;
    ShopCanvas view(content, *this->assets, shopTiles, presentation.frame);
    view.frame(40, 8, 120, 24);
    view.frame(168, 8, 104, 24);
    view.frame(40, 40, 232, 128);
    view.frame(40, 176, 232, 32);
    view.caption(Caption::Actions, 56, 16);
    view.number(presentation.gold, 7, 256, 16);
    view.currency(264, 16);

    const auto& rows = presentation.upgradeRows;
    const bool listing = state.stage == ShopStage::UpgradeList || state.stage == ShopStage::UpgradeNotice;
    if(listing) {
        for(unsigned row = 0; row < 5 && state.first + row < rows.size(); ++row) {
            const auto& entry = rows[state.first + row];
            if(!entry.definition) continue;
            const int y = 56 + 16 * int(row);
            view.itemIcon(entry.definition->shopIcon(), 48, y);
            view.levelBadge(equipmentTier(entry.item), 232, y + 8);
        }
    } else if(presentation.upgradeCurrent && presentation.upgradeNext) {
        view.itemIcon(presentation.upgradeCurrent->shopIcon(), 48, 48);
        view.levelBadge(equipmentTier(presentation.upgradeCurrent->id), 232, 56);
    }

    auto image = view.render();
    if(listing) {
        for(unsigned row = 0; row < 5 && state.first + row < rows.size(); ++row) {
            const auto& entry = rows[state.first + row];
            if(!entry.definition) continue;
            const int y = 56 + 16 * int(row);
            view.text(image, this->assets->itemNames.at(equipmentBaseId(entry.item)), 72, y, false, 168);
            if(entry.wearer) view.text(image, this->assets->characterInterface(entry.wearer).nameGlyphs, 176, y);
        }
        if(state.stage == ShopStage::UpgradeList)
            view.cursor(image, 40, 56 + 16 * int(state.row - state.first), presentation.frame);
        if(const auto& access = presentation.upgradeAccess) {
            const std::string cap = "上限+" + std::to_string(access->tierCap);
            view.utf8(image,
                      access->nextTier ? cap + " 升+" + std::to_string(access->nextTier) + "需" +
                                             std::to_string(access->nextRequiredLevel) + "级"
                                       : "已强化至+10",
                      48, 144, 268);
        }
    } else if(presentation.upgradeCurrent && presentation.upgradeNext) {
        const auto& current = *presentation.upgradeCurrent;
        const bool inheriting = state.stage == ShopStage::UpgradeInherit || state.stage == ShopStage::UpgradeOverflow;
        const auto& next = inheriting && presentation.upgradeDestination ? *presentation.upgradeDestination
                                                                         : *presentation.upgradeNext;
        view.text(image, this->assets->itemNames.at(equipmentBaseId(current.id)), 72, 48);
        unsigned slot = 0;
        const auto stat = [&](const char* label, int64_t from, int64_t to) {
            if(!from && !to) return;
            view.utf8(image, std::string(label) + std::to_string(from) + "→" + std::to_string(to), slot % 2 ? 152 : 56,
                      72 + 16 * int(slot / 2), slot % 2 ? 248 : 144);
            ++slot;
        };
        stat("攻", current.attack, next.attack);
        stat("防", current.defense, next.defense);
        stat("仙", current.magicDefense, next.magicDefense);
        stat("智", current.intelligence, next.intelligence);
        stat("速", current.speed, next.speed);
        stat("血", int64_t(current.maxHp), int64_t(next.maxHp));
        if(state.stage == ShopStage::UpgradeMenu) {
            view.utf8(image, "银两升级", 56, 112);
            view.utf8(image, "以旧抵新", 56, 132);
            view.utf8(image, "返回", 56, 152);
            view.utf8(image, presentation.donors.empty() ? "无更高旧装" : "经验传承70%", 152, 132, 272);
            view.cursor(image, 40, 112 + 20 * int(state.operation), presentation.frame);
        } else if(state.stage == ShopStage::UpgradeDirect && presentation.upgradeQuote) {
            view.utf8(image, "费用 " + std::to_string(presentation.upgradeQuote->rawCost), 56, 136, 144);
            view.utf8(image, "余额 " + std::to_string(presentation.gold), 152, 136, 272);
        } else if(inheriting && presentation.inheritQuote) {
            view.utf8(image, "目标 +" + std::to_string(presentation.inheritQuote->destTier), 56, 120, 144);
            view.utf8(image, "余额 " + std::to_string(presentation.gold), 152, 120, 272);
            view.utf8(image, "费用 " + std::to_string(presentation.inheritQuote->rawCost), 56, 140, 144);
            view.utf8(image, "折抵 " + std::to_string(presentation.inheritQuote->credit), 152, 140, 272);
            view.utf8(image, "实付 " + std::to_string(presentation.inheritQuote->netGold), 48, 184, 128);
        }
    }
    // The bottom frame always states what the two buttons do on this screen.
    switch(state.stage) {
    case ShopStage::UpgradeList: view.utf8(image, "上下选择 确认查看 取消返回", 48, 184); break;
    case ShopStage::UpgradeMenu: view.utf8(image, "上下选择 确认 取消返回", 48, 184); break;
    case ShopStage::UpgradeDirect: view.utf8(image, "确认升级 取消返回", 136, 184, 272); break;
    case ShopStage::UpgradeInherit: view.utf8(image, "确认传承 取消返回", 136, 184, 272); break;
    case ShopStage::UpgradeOverflow:
        view.utf8(image, "超出不退现", 48, 184, 128);
        view.utf8(image, "确认传承 取消返回", 136, 184, 272);
        break;
    case ShopStage::UpgradeNotice:
        view.utf8(image,
                  state.notice == "success"   ? "强化成功"
                  : state.notice == "poor"    ? "金币不足"
                  : state.notice == "full"    ? "背包空间不足"
                  : state.notice == "missing" ? "没有可用的旧物"
                                              : "无法强化",
                  48, 184);
        break;
    default: break;
    }
    const auto& labels = *presentation.labels;
    view.text(image, labels.forge, 120, 16);
    view.text(image, labels.cost, 176, 16);
    view.cursor(image, 104, 16, presentation.frame, false);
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
        if(recipe && presentation.recipeProduct) {
            const auto& prod = *presentation.recipeProduct;
            const auto statText = [&](const char* label, int64_t value, int x, int right) {
                panelUtf8Line(content, image, label + std::to_string(value), x, 168, right, 0xffffff);
            };
            statText("攻", prod.attack, 48, 92);
            statText("防", prod.defense, 92, 140);
            statText("仙", prod.magicDefense, 140, 188);
            statText("智", prod.intelligence, 188, 232);
            statText("速", prod.speed, 232, 272);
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
