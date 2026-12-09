#include "tt/world/session.hpp"
#include <stdexcept>

namespace tt {
void FieldInteraction::reset(){close();menu={};shop={};treasure={};}
void FieldInteraction::close(){request={};shelf=nullptr;}
void FieldInteraction::openMenu(){
    menu={};request={};request.kind=WorldInteractionKind::Menu;
}
void FieldInteraction::openLoadRecords(){openMenu();menu.page=MenuPage::LoadRecords;menu.rootRow=8;}
void FieldInteraction::openRecords(RecordAction action){openMenu();menu.page=MenuPage::Records;menu.rootRow=8;menu.stage=MenuStage::List;menu.action=action==RecordAction::Load;}
void FieldInteraction::openShop(const std::string& shelfId){
    shelf = &shopWorld.merchantStock(shelfId);
    shop={};shop.shelfId=shelfId;request={};request.kind=WorldInteractionKind::Shop;
}
const std::vector<unsigned>& FieldInteraction::merchantShelf() const {
    if(request.kind!=WorldInteractionKind::Shop||!shelf)throw std::logic_error("No merchant shelf is active");
    return *shelf;
}
unsigned FieldInteraction::equipmentCandidateCount(unsigned field) const {
    const auto* character = menuWorld.formalCharacter(menu.actor);
    if(request.kind!=WorldInteractionKind::Menu||menu.page!=MenuPage::Equipment||menu.stage!=MenuStage::List
        ||menu.field!=field||!character)throw std::runtime_error("Equipment candidates are not active");
    return unsigned(menuWorld.equipmentOptions(character->id, equipmentSlotFromIndex(field)).size());
}
unsigned FieldInteraction::equipmentCandidateItem(unsigned field,unsigned row) const {
    const auto count=equipmentCandidateCount(field);
    if(row>=count)throw std::runtime_error("Equipment candidate row outside list");
    const auto* character = menuWorld.formalCharacter(menu.actor);
    const auto rows = menuWorld.equipmentOptions(character->id, equipmentSlotFromIndex(field));
    const auto& entry=rows.at(row);return entry?entry->item:0;
}
void FieldInteraction::openTreasure(const Reward& reward,bool fromBackup,bool collectWorldTreasure){
    treasure={};treasure.reward=reward;treasure.fromBackup=fromBackup;
    treasure.collectWorldTreasure=collectWorldTreasure;
    request={fromBackup?WorldInteractionKind::TacticRecipient:WorldInteractionKind::Treasure,reward};
    if(!fromBackup) audio.playFieldSound(SoundSignal::TreasureOpen);
    treasure.stage=reward.kind==RewardKind::Tactic?TreasureStage::Recipient:TreasureStage::Notice;
    if(fromBackup){treasure.stage=TreasureStage::Recipient;treasure.notice="请选择一名武将学习获得的计策。";}
    else if(treasure.stage==TreasureStage::Recipient)treasure.notice="发现计策，请选择学习的武将。";
    else{
        const auto result = treasureWorld.claimReward(reward, 0, collectWorldTreasure && !fromBackup);
        switch(result){
        case RewardClaimResult::Granted:treasure.notice="获得了奖励。按确认继续。";break;
        case RewardClaimResult::BagFull:case RewardClaimResult::KeySlotsFull:
            treasure.notice="物品栏已满，暂时无法领取。";break;
        case RewardClaimResult::GoldLimit:treasure.notice="金钱已达上限，暂时无法领取。";break;
        case RewardClaimResult::AlreadyCollected:treasure.notice="已经领取过这份奖励。";break;
        default:throw std::logic_error("Unexpected reward result without a recipient");
        }
    }
}
void FieldInteraction::step(const InputFrame& input){
    switch(request.kind){
    case WorldInteractionKind::Menu:menuStep(input.pressed);break;
    case WorldInteractionKind::Shop:shopStep(input);break;
    case WorldInteractionKind::Treasure:case WorldInteractionKind::TacticRecipient:treasureStep(input.pressed);break;
    case WorldInteractionKind::None:break;
    }
}
std::optional<RecordRequest> FieldInteraction::takeRecordRequest(){auto result=menu.recordRequest;menu.recordRequest.reset();return result;}
void FieldInteraction::setRecordPreviews(std::array<RecordPreview,3> previews){
    for(const auto& preview : previews)
        if(preview.valid)
            for(auto id : preview.party)
                if(id) menuWorld.characterSprite(id);
    menu.recordPreviews=std::move(previews);menu.recordPreviewsLoaded=true;
}
unsigned FieldInteraction::treasureSprite(unsigned slot) const {
    const auto id=treasureCharacter(slot);
    return treasureWorld.characterSprite(id);
}
CharacterId FieldInteraction::treasureCharacter(size_t seat) const {
    return treasureWorld.rewardRecipient(seat, treasure.fromBackup);
}
std::array<uint8_t, PartyRoster::recordPreviewCapacity>
FieldInteraction::previewSprites(const RecordPreview& record) const {
    std::array<uint8_t, PartyRoster::recordPreviewCapacity> result{};
    if(record.valid)
        for(size_t slot = 0; slot < result.size(); ++slot)
            if(record.party[slot]) result[slot] = uint8_t(menuWorld.characterSprite(record.party[slot]));
    return result;
}
Json FieldInteraction::observe() const {
    const auto record=menu.recordRequest;
    return { { "kind", unsigned(request.kind) },
             { "menu",
               { { "page", unsigned(menu.page) },
                 { "stage", unsigned(menu.stage) },
                 { "row", menu.row },
                 { "actor", menu.actor },
                 { "field", menu.field },
                 { "recipient", menu.recipient },
                 { "action", menu.action },
                 { "first", menu.first },
                 { "root_row", menu.rootRow },
                 { "prompt", menu.prompt },
                 { "armed", menu.armed ? Json(*menu.armed) : Json(nullptr) },
                 { "party_from", menu.partyFrom ? Json(*menu.partyFrom) : Json(nullptr) },
                 { "choosing_actor", menu.choosingActor },
                 { "next_page", unsigned(menu.nextPage) },
                 { "record_request", record ? unsigned(record->action) + 1 : 0 } } },
             { "shop",
               { { "stage", unsigned(shop.stage) },
                 { "sell", shop.sell },
                 { "forge", shop.forge },
                 { "first_material", shop.firstMaterial },
                 { "second_material", shop.secondMaterial },
                 { "second_row", shop.secondRow },
                 { "operation", shop.operation },
                 { "notice", shop.notice },
                 { "shelf", shop.shelfId },
                 { "row", shop.row },
                 { "quantity", shop.quantity },
                 { "first", shop.first },
                 { "repeat", shop.repeat } } },
             { "treasure",
               { { "recipient", treasure.recipient },
                 { "reward_kind", unsigned(treasure.reward.kind) },
                 { "reward_id", treasure.reward.id },
                 { "reward_amount", treasure.reward.amount },
                 { "needs_recipient", treasure.stage == TreasureStage::Recipient },
                 { "from_backup", treasure.fromBackup } } } };
}
}
