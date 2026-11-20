#include "tt/world/session.hpp"
#include <stdexcept>

namespace tt {
void FieldInteraction::reset(){close();menu={};shop={};treasure={};pressed=0;}
void FieldInteraction::close(){request={};shelf=nullptr;}
void FieldInteraction::openMenu(){
    menu={};request={};request.kind=WorldInteractionKind::Menu;world.palettePulse.suspend();
}
void FieldInteraction::openLoadRecords(){openMenu();menu.page=MenuPage::LoadRecords;menu.rootRow=8;}
void FieldInteraction::openRecords(RecordAction action){openMenu();menu.page=MenuPage::Records;menu.rootRow=8;menu.stage=MenuStage::List;menu.action=action==RecordAction::Load;}
void FieldInteraction::openShop(const std::string& shelfId){
    shelf=&world.economy.shopShelf(shelfId);
    shop={};shop.shelfId=shelfId;request={};request.kind=WorldInteractionKind::Shop;world.eventReady=false;
}
const std::vector<unsigned>& FieldInteraction::merchantShelf() const {
    if(request.kind!=WorldInteractionKind::Shop||!shelf)throw std::logic_error("No merchant shelf is active");
    return *shelf;
}
void FieldInteraction::openTreasure(const Reward& reward,bool fromBackup,bool collectWorldTreasure){
    treasure={};treasure.reward=reward;treasure.fromBackup=fromBackup;
    treasure.collectWorldTreasure=collectWorldTreasure;
    request={fromBackup?WorldInteractionKind::TacticRecipient:WorldInteractionKind::Treasure,reward};world.eventReady=false;
    if(!fromBackup)world.requestAudio(0x807b);
    treasure.stage=reward.kind==RewardKind::Tactic?TreasureStage::Recipient:TreasureStage::Notice;
    if(fromBackup){treasure.stage=TreasureStage::Recipient;treasure.notice="请选择一名武将学习获得的计策。";}
    else if(treasure.stage==TreasureStage::Recipient)treasure.notice="发现计策，请选择学习的武将。";
    else treasure.notice=world.claimReward(reward,0,collectWorldTreasure&&!fromBackup)?"获得了奖励。按确认继续。":"物品栏已满，暂时无法领取。";
}
void FieldInteraction::step(uint8_t held,uint8_t edge){
    pressed=edge;
    switch(request.kind){
    case WorldInteractionKind::Menu:menuStep();break;
    case WorldInteractionKind::Shop:shopStep(held);break;
    case WorldInteractionKind::Treasure:case WorldInteractionKind::TacticRecipient:treasureStep();break;
    case WorldInteractionKind::None:break;
    }
}
std::optional<RecordRequest> FieldInteraction::takeRecordRequest(){auto result=menu.recordRequest;menu.recordRequest.reset();return result;}
void FieldInteraction::setRecordPreviews(std::array<RecordPreview,3> previews){
    for(const auto& preview:previews)if(preview.valid)for(auto id:preview.party)if(id)world.rules.characterCatalog().at(id);
    menu.recordPreviews=std::move(previews);menu.recordPreviewsLoaded=true;
}
unsigned FieldInteraction::treasureSprite(unsigned slot) const {
    const auto id=treasureCharacter(slot);
    return id?world.rules.characterCatalog().at(id).worldActorId:0;
}
CharacterId FieldInteraction::treasureCharacter(size_t seat) const {
    return treasure.fromBackup?world.rememberedFormation.at(seat):world.roster.snapshot().formation.at(seat);
}
std::array<uint8_t,8> FieldInteraction::previewSprites(const RecordPreview& record) const {
    std::array<uint8_t,8> result{};
    if(record.valid)for(size_t slot=0;slot<8;++slot)if(record.party[slot])result[slot]=uint8_t(world.rules.characterCatalog().at(record.party[slot]).worldActorId);
    return result;
}
Json FieldInteraction::observe() const {
    const auto record=menu.recordRequest;
    return {{"kind",unsigned(request.kind)},
        {"menu",{{"page",unsigned(menu.page)},{"stage",unsigned(menu.stage)},{"row",menu.row},{"actor",menu.actor},{"field",menu.field},
            {"recipient",menu.recipient},{"action",menu.action},{"first",menu.first},{"root_row",menu.rootRow},{"prompt",menu.prompt},
            {"armed",menu.armed},{"party_from",menu.partyFrom},{"choosing_actor",menu.choosingActor},{"next_page",unsigned(menu.nextPage)},
            {"record_request",record?unsigned(record->action)+1:0}}},
        {"shop",{{"stage",unsigned(shop.stage)},{"sell",shop.sell},{"forge",shop.forge},{"first_material",shop.firstMaterial},{"second_material",shop.secondMaterial},{"second_row",shop.secondRow},{"operation",shop.operation},{"notice",shop.notice},{"shelf",shop.shelfId},{"row",shop.row},{"quantity",shop.quantity},{"first",shop.first},{"repeat",shop.repeat}}},
        {"treasure",{{"recipient",treasure.recipient},{"reward_kind",unsigned(treasure.reward.kind)},{"reward_id",treasure.reward.id},{"reward_amount",treasure.reward.amount},{"needs_recipient",treasure.stage==TreasureStage::Recipient},{"from_backup",treasure.fromBackup}}}};
}
unsigned WorldSession::formalSprite(size_t slot) const {
    const auto id=roster.snapshot().formation.at(slot);return id?rules.characterCatalog().at(id).worldActorId:0;
}
const OriginalCharacter* WorldSession::formalCharacter(size_t seat) const {
    const auto id=roster.snapshot().formation.at(seat);
    if(!id)return nullptr;
    const auto found=roster.snapshot().records.find(id);
    return found==roster.snapshot().records.end()?nullptr:&found->second;
}
bool WorldSession::formalRear(size_t seat) const {
    const auto id=roster.snapshot().formation.at(seat);
    return id&&roster.isRear(id);
}

}
