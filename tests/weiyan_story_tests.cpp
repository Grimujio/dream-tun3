#include "tt/world/session.hpp"
#include "story_checkpoint_fixture.hpp"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok, const std::string& message) {
    if(!ok) throw std::runtime_error(message);
}
}

int main(int argc, char** argv) {
    try {
        check(argc == 2, "Expected compiled content");
        tt::Content content(tt::fs::u8path(argv[1]));
        auto session = tt::test::stableNewGameSession(content);
        auto& world = *session;
        auto party = world.party();
        for(const tt::CharacterId id : { 2u, 3u, 5u })
            check(party.recruit(id) == tt::RecruitmentResult::Joined, "Xinye fixture could not assemble the vanguard");
        for(const tt::CharacterId id : { 2u, 3u }) {
            auto member = party.characterAtLevel(id, 5000);
            member.equipment = party.character(id).equipment;
            party.replaceRecord(id, member);
        }
        party.setFormation({ 1, 2, 3, 5 });
        world.commitParty(party.snapshot());
        world.startEvent({ u8"主线/区域00事件043/步骤000", 43 });

        unsigned battleCount = 0, frames = 0;
        bool challengeDialogueSeen = false, defeatDialogueSeen = false, rescueStarted = false;
        while(frames < 60000 && !world.freeToMove()) {
            if(world.talking() && world.eventNode() == u8"主线/区域00事件043/步骤009") challengeDialogueSeen = true;
            if(world.talking() && world.eventNode() == u8"主线/区域00事件043/步骤011") defeatDialogueSeen = true;
            if(world.battling()) {
                const auto& battle = world.battle();
                if(!rescueStarted) {
                    check(battleCount == 0 && battle.state.kind == 20, "Unexpected Xinye battle before the rescue");
                    check(!world.party().inParty(9), "Wei Yan formally fought in Liu Bei's rescue battle");
                    check(battle.state.characterOrder() == std::array<uint8_t, 4>{ 1, 2, 3, 5 },
                          "Liu Bei's rescue battle did not use Liu Bei, Guan Yu, Zhang Fei and Zhao Yun");
                    rescueStarted = true;
                }
                for(auto actor : battle.readyAllies())
                    if(const auto target = battle.preferredTarget(actor, {}))
                        world.battleCommand({ actor, tt::BattleAttack{ *target } });
            }
            const bool wasBattle = world.battling();
            world.step(frames % 17 ? tt::InputActions{} : tt::InputAction::Confirm);
            if(wasBattle && !world.battling()) {
                check(world.battle().outcome == tt::BattlePhase::Victory,
                      "Liu Bei's rescue battle did not win normally");
                ++battleCount;
            }
            ++frames;
        }
        check(frames < 60000, "Xinye story did not return to free movement");
        check(battleCount == 1, "Xinye story ran a battle beyond the rescue battle");
        check(challengeDialogueSeen && defeatDialogueSeen,
              "Wei Yan and Zhang Ji's dialogue-only confrontation was skipped");
        check(!world.finished() && world.canSave(), "Wei Yan's recruitment did not leave a stable checkpoint");
        check(world.party().inParty(9), "Wei Yan did not join after Zhang Ji was defeated");
        check(world.party().snapshot().formation == tt::PartyFormation{ 1, 2, 3, 5, 9, 0, 0, 0, 0 },
              "Wei Yan did not enter the first reserve slot");
        check(world.party().reserveMembers() == std::vector<tt::CharacterId>({ 9 }),
              "Wei Yan did not enlist as a reserve");

        const auto checkpoint = world.checkpoint();
        check(checkpoint.at("party").at("formation").size() == 9, "Nine-party formation was not persisted");
        const auto preview =
            tt::recordPreview(world.observe().at("frame"), world.playthrough(), world.party().snapshot().formation);
        check(preview.playthrough == world.playthrough(), "Record preview lost playthrough");
        check(preview.party == std::array<tt::CharacterId, 8>{ 1, 2, 3, 5, 9, 0, 0, 0 },
              "Record preview did not show only the first eight party members");
        auto loaded = tt::WorldSession::fromCheckpoint(content, checkpoint);
        check(loaded->party().snapshot().formation == world.party().snapshot().formation,
              "Loaded checkpoint changed party order");
        std::cout << "PASS Xinye Wei Yan dialogue, Liu Bei rescue battle, reserve recruitment and eight-member record "
                     "preview; "
                  << frames << " frames; constructed event entry, no natural-route claim\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
