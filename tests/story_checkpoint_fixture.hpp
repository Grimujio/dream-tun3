#pragma once
#include "tt/world/session.hpp"
#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>

namespace tt::test {
inline std::unique_ptr<WorldSession> stableNewGameSession(const Content& content){
    auto world=std::make_unique<WorldSession>(content);world->newGame();
    for(unsigned frame=0;frame<8000&&!world->freeToMove();++frame)
        world->step(frame%17?InputActions{}:InputAction::Confirm);
    if(!world->freeToMove()||!world->canSave())throw std::runtime_error("Opening did not stabilize for checkpoint fixture");
    return world;
}
// Bag fixtures are assembled through the checkpoint's own inventory format.
inline Json bagFixture(Json checkpoint,const std::vector<std::array<unsigned,3>>& stacks){
    auto& bag=checkpoint.at("inventory").at("bag");
    for(auto& row:bag)row=Json::array({0,0});
    for(const auto& stack:stacks)bag.at(stack.at(0))=Json::array({stack.at(1),stack.at(2)});
    return checkpoint;
}
inline Json fullBagFixture(Json checkpoint){
    auto& bag=checkpoint.at("inventory").at("bag");
    for(auto& row:bag)row=Json::array({1,99});
    return checkpoint;
}
inline Json stableNewGameCheckpoint(const Content& content){
    return stableNewGameSession(content)->checkpoint();
}

// Story battle fixtures give Guan Yu and Zhang Fei level 5000.
inline void prepareStoryVanguard(WorldSession& world,bool injured=false){
    auto party=world.party();
    for(const CharacterId id:{2u,3u}){
        party.recruit(id);
        auto member=party.characterAtLevel(id,5000);
        member.equipment=party.character(id).equipment;
        party.replaceRecord(id,member);
    }
    if(injured)for(const auto id:party.activeMembers()){
        auto member=party.character(id);
        member.hp=1;
        party.replaceRecord(id,member);
    }
    world.commitParty(party.snapshot());
}

inline Json faceLeader(Json checkpoint,int x=32,int y=0,unsigned direction=1){
    const auto leader=checkpoint.at("party").at("formation").at(0).get<CharacterId>();
    bool changed=false;
    for(auto& actor:checkpoint["scene"]["actors"]){
        if(actor.at("source")!="party"||actor.at("reference").at("id")!=leader)continue;
        actor["position"]["x"]=x;actor["position"]["y"]=y;
        actor["position"]["direction"]=direction;actor["position"]["pose"]=direction*4;
        changed=true;break;
    }
    if(!changed)throw std::runtime_error("Checkpoint has no leader actor");
    return checkpoint;
}

inline unsigned inventoryQuantity(const WorldSession& world,unsigned item){
    unsigned quantity=0;
    for(const auto& entry:world.bagEntries())
        if(entry.item==item)quantity+=entry.quantity;
    return quantity;
}
}
