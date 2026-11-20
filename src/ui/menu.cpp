#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
void FieldInteraction::menuStep(){
    auto candidate=world.roster.snapshot();
    bool rosterCandidateChanged=false;
    auto& inventory=world.inventory;auto& battleDisplay=world.battleDisplay;
    auto characterForActor=[&](CharacterId id)->OriginalCharacter*{
        const auto found=candidate.records.find(id);
        return found==candidate.records.end()?nullptr:&found->second;
    };
    auto fieldGroupRecoveryTargets=[&]{std::vector<OriginalCharacter*> targets;
        for(const auto id:fieldRecoveryTargets(candidate))
            targets.push_back(&candidate.records.at(id));
        return targets;
    };
    auto requestAudio=[&](unsigned sound){world.requestAudio(sound);};
    const auto oldMenu=menu;const auto oldRequest=request;const auto oldDisplay=battleDisplay;const auto pulse=world.palettePulse;const auto sounds=world.audioRequests;const auto oldAudio=world.lastAudio;
    auto execute=[&]{

    auto sound=[&](unsigned id=0x806b){requestAudio(id);};
    auto root=[&]{menu.page=MenuPage::Root;menu.row=menu.rootRow;menu.stage=MenuStage::Overview;menu.first=0;menu.prompt=0;menu.armed=255;menu.partyFrom=255;menu.choosingActor=false;};
    auto actorsCount=[&]{unsigned count=0;while(count<4&&characterForActor(candidate.formation[count]))++count;return count;};
    auto move=[&](unsigned& row,unsigned count){if(!count)return;if(pressed&1){row=(row+count-1)%count;sound(0x806c);}else if(pressed&2){row=(row+1)%count;sound(0x806c);}};
    auto grid=[&](unsigned& row,unsigned count,unsigned visible){
        if(!count){row=menu.first=0;return;}unsigned old=row;
        if((pressed&1)&&row>=2)row-=2;else if((pressed&2)&&row+2<count)row+=2;else if((pressed&4)&&row) --row;else if((pressed&8)&&row+1<count)++row;
        if(row!=old)sound(0x806c);
        if(row<menu.first)menu.first=row&~1u;else if(row>=menu.first+visible)menu.first=(row-visible+2)&~1u;
    };
    if(menu.choosingActor){
        move(menu.actor,4);if(pressed&16){menu.choosingActor=false;menu.row=menu.rootRow;sound();return;}
        if(pressed&64){if(!characterForActor(candidate.formation[menu.actor])){sound(0x807e);return;}menu.choosingActor=false;menu.page=menu.nextPage;menu.row=0;menu.stage=MenuStage::Overview;menu.first=0;menu.field=0;menu.action=0;menu.armed=255;sound();}return;
    }
    if(menu.page==MenuPage::Root){
        if(pressed&16){close();world.palettePulse.resume();sound();return;}
        move(menu.row,9);menu.rootRow=menu.row;
        if(pressed&64){constexpr MenuPage pages[]={MenuPage::Items,MenuPage::Tactics,MenuPage::Equipment,MenuPage::Status,MenuPage::Keys,MenuPage::Reserve,MenuPage::Formation,MenuPage::Display,MenuPage::Records};menu.nextPage=pages[menu.row];menu.stage=MenuStage::Overview;menu.first=0;menu.field=0;menu.action=0;menu.armed=255;menu.partyFrom=255;
            if(menu.row>=1&&menu.row<=3){menu.choosingActor=true;menu.actor=0;}
            else {menu.page=menu.nextPage;menu.actor=0;menu.row=menu.page==MenuPage::Display?battleDisplay:0;if(menu.page==MenuPage::Records)menu.recordPreviewsLoaded=false;}
            sound();}return;
    }
    if(menu.page==MenuPage::Formation||menu.page==MenuPage::Reserve){
        if(pressed&16){if(menu.partyFrom!=255){menu.row=menu.partyFrom;menu.partyFrom=255;}else root();sound();return;}
        if(menu.page==MenuPage::Reserve)move(menu.row,4);else {if((pressed&1)&&menu.row){--menu.row;sound(0x806c);}else if((pressed&2)&&menu.row<3){++menu.row;sound(0x806c);}}
        if(pressed&64){unsigned slot=menu.row+(menu.page==MenuPage::Reserve&&menu.partyFrom!=255?4:0);if(!characterForActor(candidate.formation[slot])){sound(0x807e);return;}
            if(menu.partyFrom==255){menu.partyFrom=menu.row;if(menu.page==MenuPage::Reserve)menu.row=0;}
            else {
                if(menu.page==MenuPage::Formation&&menu.partyFrom==menu.row)world.togglePartyRank(slot);
                else world.exchangePartySlots(menu.partyFrom,slot);
                menu.row=menu.partyFrom;menu.partyFrom=255;
            }sound();}return;
    }
    if(menu.page==MenuPage::Keys){if(pressed&16){root();sound();}return;}
    if(menu.page==MenuPage::Display){move(menu.row,2);if(pressed&80){if(pressed&64)battleDisplay=menu.row;root();sound();}return;}
    if(isRecordPage(menu.page)){
        const bool loadOnly=menu.page==MenuPage::LoadRecords;
        if(!loadOnly&&menu.stage==MenuStage::Overview){if(pressed&12){menu.action=(pressed&4)?0:1;sound(0x806c);}if(pressed&16){root();sound();}else if(pressed&64){menu.stage=MenuStage::List;menu.row=0;sound();}}
        else {move(menu.row,3);if(pressed&16){if(loadOnly)root();else menu.stage=MenuStage::Overview;sound();}else if(pressed&64){menu.recordRequest=RecordRequest{loadOnly||menu.action?RecordAction::Load:RecordAction::Save,menu.row};if(!loadOnly)menu.stage=MenuStage::Overview;sound();}}return;
    }
    const unsigned actor=candidate.formation[menu.actor];
    auto* selectedCharacter=characterForActor(actor);
    if(!selectedCharacter){root();return;}
    auto& character=*selectedCharacter;
    auto backActor=[&]{menu.page=MenuPage::Root;menu.choosingActor=true;menu.row=menu.rootRow;menu.stage=MenuStage::Overview;menu.first=0;menu.armed=255;};
    if(menu.page==MenuPage::Status){if(pressed&16){backActor();sound();}return;}
    if(menu.page==MenuPage::Items){
        const auto entries=inventory.entries();
        if(menu.stage==MenuStage::Overview){if(pressed&16){root();sound();return;}if(pressed&12){menu.action=(menu.action+((pressed&4)?2:1))%3;sound(0x806c);}if(pressed&64){if(menu.action==1){if(!inventory.sort()){sound(0x807e);return;}menu.row=0;menu.first=0;}else {menu.stage=MenuStage::List;menu.row=0;menu.first=0;}sound();}return;}
        if(menu.stage==MenuStage::List){
            if(pressed&16){if(menu.armed!=255)menu.armed=255;else menu.stage=MenuStage::Overview;sound();return;}
            grid(menu.row,unsigned(entries.size()),16);
            if(pressed&64){const auto entry=inventory.entryAt(menu.row);
                if(menu.action==2){if(entry.item)menu.stage=MenuStage::Confirm;else sound(0x807e);}
                else if(menu.armed==255)menu.armed=menu.row;
                else if(menu.armed!=menu.row){
                    const bool changed=inventory.exchange(inventory.referenceAt(menu.armed),inventory.referenceAt(menu.row));
                    menu.armed=255;sound(changed?0x806b:0x807e);
                }
                else {menu.armed=255;const auto item=entry.item?inventory.items().find(entry.item):inventory.items().end();
                    if(item!=inventory.items().end()&&(item->second.type&15)==10){menu.stage=MenuStage::Recipient;menu.recipient=0;sound();}else sound(0x807e);}
            }return;
        }
        if(menu.stage==MenuStage::Confirm){if(pressed&16){menu.stage=MenuStage::List;sound();}else if(pressed&64){inventory.discard(menu.row);menu.stage=MenuStage::List;sound();}return;}
        if(pressed&16){menu.stage=MenuStage::List;sound();return;}move(menu.recipient,4);
        if(pressed&64){const auto selected=inventory.entryAt(menu.row);unsigned id=candidate.formation[menu.recipient],item=selected.item;bool changed=false;
            if((item==45||item==46)&&selected.quantity){
                const auto targets=fieldGroupRecoveryTargets();
                for(const auto* target:targets)changed|=target->hp!=target->maxHp||target->mp!=target->maxMp;
                if(changed){
                    const unsigned amount=item==45?100:999;
                    for(auto* target:targets){
                        target->hp=uint16_t(std::min(unsigned(uint16_t(target->hp+amount)),unsigned(target->maxHp)));
                        target->mp=uint16_t(std::min(unsigned(uint16_t(target->mp+amount)),unsigned(target->maxMp)));
                    }
                    inventory.consume(menu.row);
                    rosterCandidateChanged=true;
                }
            }
            else if(auto* target=characterForActor(id)){
                changed=inventory.use(menu.row,*target);
                if(changed)rosterCandidateChanged=true;
            }
            sound(changed?0x8061:0x807e);}return;
    }
    if(menu.page==MenuPage::Equipment){
        if(menu.stage==MenuStage::Overview){if(pressed&16){backActor();sound();return;}unsigned old=menu.field;if((pressed&1)&&menu.field>=2)menu.field-=2;else if((pressed&2)&&menu.field<4)menu.field+=2;else if((pressed&4)&&menu.field)--menu.field;else if((pressed&8)&&menu.field<5)++menu.field;if(old!=menu.field)sound(0x806c);if(pressed&64){menu.stage=MenuStage::List;menu.row=0;menu.first=0;sound();}return;}
        std::vector<std::optional<InventoryEntryView>> rows;
        if(inventory.definitions.at("equipment_categories").at(inventory.equipmentActor(character.id)-1).at(menu.field)==9&&character.equipment[menu.field])rows.push_back(std::nullopt);
        for(const auto& entry:inventory.entries())if(inventory.eligible(character.id,menu.field,entry.item))rows.push_back(entry);
        if(rows.empty()){menu.stage=MenuStage::Overview;sound(0x807e);return;}
        menu.row%=unsigned(rows.size());move(menu.row,unsigned(rows.size()));if(menu.row<menu.first)menu.first=menu.row;else if(menu.row>=menu.first+6)menu.first=menu.row-5;
        if(pressed&16){menu.stage=MenuStage::Overview;sound();}else if(pressed&64){bool changed=false;if(!rows[menu.row]){unsigned old=character.equipment[menu.field];if(!old||inventory.add(old)){character.equipment[menu.field]=0;changed=true;}}else changed=inventory.equip(character,menu.field,rows[menu.row]->slot);if(changed)rosterCandidateChanged=true;menu.stage=MenuStage::Overview;sound(changed?0x806b:0x807e);}return;
    }
    if(menu.page==MenuPage::Tactics){
        if(menu.stage==MenuStage::Overview){if(pressed&16){backActor();sound();return;}move(menu.action,3);if(pressed&64){menu.stage=MenuStage::List;menu.row=0;menu.first=0;sound();}return;}
        if(menu.stage==MenuStage::List){
            if(pressed&16){menu.stage=MenuStage::Overview;menu.armed=255;sound();return;}
            grid(menu.row,unsigned(character.tactics.size()),12);
            if(pressed&64){unsigned id=character.tactics[menu.row];menu.recipient=0;
                if(menu.action) {if(id){menu.stage=menu.action==2?MenuStage::Confirm:MenuStage::Transfer;menu.prompt=0;}}
                else if(menu.armed==255)menu.armed=menu.row;
                else {unsigned from=menu.armed;menu.armed=255;if(from!=menu.row){std::swap(character.tactics[from],character.tactics[menu.row]);rosterCandidateChanged=true;}else if(id&&id<=5&&int16_t(character.mp)>=inventory.definitions.at("field_tactic_costs").at(id).get<int>())menu.stage=MenuStage::Recipient;}
                sound();
            }return;
        }
        if(pressed&16){menu.stage=MenuStage::List;menu.prompt=0;sound();return;}
        if(menu.stage==MenuStage::Confirm){if(pressed&64){character.tactics[menu.row]=0;rosterCandidateChanged=true;menu.stage=MenuStage::List;sound();}return;}
        if(menu.stage==MenuStage::Transfer){
            std::vector<unsigned> recipients;for(unsigned i=0;i<actorsCount();++i)if(candidate.formation[i]!=actor)recipients.push_back(candidate.formation[i]);recipients.resize(3,0);move(menu.recipient,3);
            if(pressed&64){unsigned id=character.tactics[menu.row],to=recipients[menu.recipient];sound();
                auto* target=characterForActor(to);if(!target)return;
                if(!inventory.canLearn(target->id,id)){menu.prompt=3;return;}
                auto& slots=target->tactics;for(auto& value:slots){if(!value){value=uint8_t(id);character.tactics[menu.row]=0;rosterCandidateChanged=true;menu.stage=MenuStage::List;menu.prompt=0;return;}if(value==id){menu.prompt=4;return;}}menu.prompt=2;
            }return;
        }
        move(menu.recipient,4);
        if(pressed&64){
            const unsigned skill=character.tactics[menu.row];
            std::vector<OriginalCharacter*> recipients;
            if(skill==4||skill==5){
                for(unsigned i=0;i<actorsCount();++i)recipients.push_back(characterForActor(candidate.formation[i]));
            }else if(auto* target=characterForActor(candidate.formation[menu.recipient]))recipients.push_back(target);
            if(inventory.useTactic(character,skill,recipients)){rosterCandidateChanged=true;sound(0x8061);}else sound(0x807e);
        }
        return;
    }

    };
    try{execute();if(rosterCandidateChanged)world.commitPartyChange(std::move(candidate));}
    catch(...){menu=oldMenu;request=oldRequest;battleDisplay=oldDisplay;world.palettePulse=pulse;world.audioRequests=sounds;world.lastAudio=oldAudio;throw;}
}
}
