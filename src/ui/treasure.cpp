#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void FieldInteraction::treasureStep(InputActions pressed){
    if(treasure.stage==TreasureStage::Recipient){
        if(pressed.any(verticalActions)) {
            treasure.recipient = (treasure.recipient + (pressed.has(InputAction::North) ? 3 : 1)) % 4;
            audio.playFieldSound(SoundSignal::Cursor);
            return;
        }
        if(pressed.has(InputAction::Confirm)){
            const auto result = treasureWorld.claimReward(treasure.reward, treasureCharacter(treasure.recipient),
                                                          treasure.collectWorldTreasure && !treasure.fromBackup);
            switch(result){
            case RewardClaimResult::Granted:
                treasure.stage = TreasureStage::Notice;
                close();
                audio.playFieldSound(SoundSignal::Confirm);
                break;
            case RewardClaimResult::AlreadyCollected:
                treasure.stage=TreasureStage::Notice;treasure.notice="已经领取过这份奖励。";break;
            case RewardClaimResult::RecipientUnavailable:case RewardClaimResult::TacticIneligible:
            case RewardClaimResult::TacticKnown:case RewardClaimResult::TacticSlotsFull:
                treasure.notice = "这名武将不能学习、已经学会，或计策栏已满。";
                audio.playFieldSound(SoundSignal::Rejected);
                break;
            default:throw std::logic_error("Unexpected tactic reward result");
            }
            return;
        }
        if(pressed.has(InputAction::Cancel) && !treasure.fromBackup) {
            close();
            audio.playFieldSound(SoundSignal::Confirm);
        }
    }else if(pressed.has(InputAction::Confirm)){close();}
}
}
