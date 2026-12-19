// Save forge: builds a checked world save from a recipe so acceptance and
// balance saves need no hand-edited JSON or ad-hoc programs.
//   tunshi_save_forge <content-dir> <recipe.json>
// Party changes go through the party domain, placement and flags through the
// checkpoint the world itself produced, and the file through the normal save
// writer. The result is reloaded and checked against the recipe.
// Exit codes: 0 written and verified, 1 rejected, 2 play found no event,
// 3 play ended in defeat.
#include "tt/core/save_file.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/inventory/inventory.hpp"
#include "tt/scene/actors.hpp"
#include "tt/world/session.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace {
using tt::Json;
using tt::json_checks::bounded;
constexpr unsigned cellPixels=32;
constexpr unsigned walkFrames=240, playFrames=600000, settledFrames=60;

// Recipe keys, all optional except "output":
//   base        world save to start from (default: the stabilized opening of a new game)
//   flags       progress flags to add
//   map, visual scene to stand in; both or neither (default: keep the current scene)
//   cell        [x, y] party cell in scene cells (default: keep)
//   facing      north | south | west | east (default: keep)
//   formation   ordered party seats, front ranks first, 0 for empty seats
//   rear        party members moved to the rear rank; other ranks are cleared
//   barracks    party members moved into the barracks
//   level       level every general is rebuilt at; equipment and tactics are kept
//   tactics     {"<character id>": [tactic ids] | "all"}; "all" takes every tactic
//               the general can learn in id order until the slots are full
//   play        {"walk": north | south | west | east} reloads the written save,
//               walks onto the next story event and plays it without saving
//   output      path of the save to write
// Characters a recipe places without a record are recruited first.
struct Recipe {
    std::string base, output;
    std::vector<std::string> flags;
    std::optional<unsigned> map, visual;
    std::optional<std::pair<int,int>> cell;
    std::optional<std::string> facing, walk;
    std::optional<std::vector<unsigned>> formation;
    std::optional<std::vector<unsigned>> rear;
    std::vector<unsigned> barracks;
    std::optional<uint64_t> level;
    std::map<unsigned,std::vector<unsigned>> tactics;
    std::set<unsigned> everyTactic;
};

std::optional<std::string> direction(const Json& value,const char* key){
    if(value.is_null())return std::nullopt;
    if(!value.is_string())throw std::runtime_error(std::string("Recipe ")+key+" must be a direction");
    const auto name=value.get<std::string>();
    static const std::set<std::string> directions{"north","south","west","east"};
    if(!directions.count(name))throw std::runtime_error("Unknown recipe "+std::string(key)+": "+name);
    return name;
}

unsigned characterId(uint64_t value,const char* key){
    const auto id=unsigned(bounded(Json(value),UINT32_MAX));
    if(!id)throw std::runtime_error(std::string("Recipe ")+key+" has a zero id");
    return id;
}

std::vector<unsigned> idList(const Json& value,const char* key,bool allowZero){
    if(!value.is_array())throw std::runtime_error(std::string("Recipe ")+key+" must be an array");
    std::vector<unsigned> result;
    for(const auto& entry:value){
        const auto id=unsigned(bounded(entry,UINT32_MAX));
        if(!id&&!allowZero)throw std::runtime_error(std::string("Recipe ")+key+" has a zero id");
        result.push_back(id);
    }
    return result;
}

Recipe parse(const Json& document){
    if(!document.is_object())throw std::runtime_error("Recipe must be an object");
    static const std::set<std::string> keys{"base","flags","map","visual","cell","facing","formation","rear",
                                             "barracks","level","tactics","play","output"};
    for(auto it=document.begin();it!=document.end();++it)
        if(!keys.count(it.key()))throw std::runtime_error("Unknown recipe key: "+it.key());
    Recipe recipe;
    if(!document.contains("output")||!document.at("output").is_string())throw std::runtime_error("Recipe needs an output path");
    recipe.output=document.at("output").get<std::string>();
    if(document.contains("base")){
        if(!document.at("base").is_string())throw std::runtime_error("Recipe base must be a path");
        recipe.base=document.at("base").get<std::string>();
    }
    if(document.contains("flags")){
        if(!document.at("flags").is_array())throw std::runtime_error("Recipe flags must be an array");
        for(const auto& flag:document.at("flags")){
            if(!flag.is_string()||flag.get<std::string>().empty())throw std::runtime_error("Recipe flags must name progress flags");
            recipe.flags.push_back(flag.get<std::string>());
        }
    }
    if(document.contains("map"))recipe.map=unsigned(bounded(document.at("map"),UINT32_MAX));
    if(document.contains("visual"))recipe.visual=unsigned(bounded(document.at("visual"),UINT32_MAX));
    if(recipe.map.has_value()!=recipe.visual.has_value())throw std::runtime_error("Recipe map and visual go together");
    if(document.contains("cell")){
        const auto& cell=document.at("cell");
        if(!cell.is_array()||cell.size()!=2||cell.at(0)>1024||cell.at(1)>1024)
            throw std::runtime_error("Recipe cell must be [x, y] inside the scene");
        recipe.cell=std::make_pair(cell.at(0).get<int>(),cell.at(1).get<int>());
    }
    if(document.contains("facing"))recipe.facing=direction(document.at("facing"),"facing");
    if(document.contains("formation"))recipe.formation=idList(document.at("formation"),"formation",true);
    if(document.contains("rear"))recipe.rear=idList(document.at("rear"),"rear",false);
    if(document.contains("barracks"))recipe.barracks=idList(document.at("barracks"),"barracks",false);
    if(document.contains("level")){
        recipe.level=bounded(document.at("level"),UINT64_MAX);
        if(!*recipe.level)throw std::runtime_error("Recipe level must be positive");
    }
    if(document.contains("tactics")){
        const auto& tactics=document.at("tactics");
        if(!tactics.is_object())throw std::runtime_error("Recipe tactics must map character ids to tactic ids");
        for(auto it=tactics.begin();it!=tactics.end();++it){
            size_t used=0;
            const auto id=unsigned(std::stoul(it.key(),&used));
            if(used!=it.key().size()||it.key().front()=='-')throw std::runtime_error("Recipe tactics keys must be character ids");
            if(it.value().is_string()&&it.value()=="all")recipe.everyTactic.insert(characterId(id,"tactics"));
            else recipe.tactics[characterId(id,"tactics")]=idList(it.value(),"tactics",false);
        }
    }
    if(document.contains("play")){
        const auto& play=document.at("play");
        if(!play.is_object()||!play.contains("walk"))throw std::runtime_error("Recipe play must be {\"walk\": direction}");
        recipe.walk=direction(play.at("walk"),"play walk");
    }
    return recipe;
}

std::unique_ptr<tt::WorldSession> newGame(const tt::Content& content){
    auto world=std::make_unique<tt::WorldSession>(content);
    world->newGame();
    for(unsigned frame=0;frame<8000&&!world->freeToMove();++frame)
        world->step(tt::InputActions(frame%17?tt::InputActions():tt::InputActions(tt::InputAction::Confirm)));
    if(!world->canSave())throw std::runtime_error("A new game did not reach a savable field");
    return world;
}

void applyParty(const tt::Content& content,tt::WorldSession& world,const Recipe& recipe){
    if(!recipe.level&&!recipe.formation&&!recipe.rear&&recipe.tactics.empty()&&recipe.everyTactic.empty()&&
       recipe.barracks.empty())return;
    auto party=world.party();
    std::set<unsigned> placed(recipe.barracks.begin(),recipe.barracks.end());
    if(recipe.rear)placed.insert(recipe.rear->begin(),recipe.rear->end());
    if(recipe.formation)for(auto id:*recipe.formation)if(id)placed.insert(id);
    for(const auto& entry:recipe.tactics)placed.insert(entry.first);
    for(auto id:recipe.everyTactic)placed.insert(id);
    for(auto id:placed)
        if(party.recruit(id)==tt::RecruitmentResult::PartyFull&&!party.inParty(id))
            throw std::runtime_error("No party room to recruit character "+std::to_string(id));
    if(recipe.level)
        for(auto id:placed){
            auto rebuilt=party.characterAtLevel(id,*recipe.level);
            rebuilt.equipment=party.character(id).equipment;
            rebuilt.tactics=party.character(id).tactics;
            party.replaceRecord(id,rebuilt);
        }
    const tt::Inventory inventory(content);
    for(const auto& [id,tactics]:recipe.tactics)
        for(auto tactic:tactics)
            if(!inventory.canLearn(id,tactic))
                throw std::runtime_error("Character "+std::to_string(id)+" cannot learn tactic "+std::to_string(tactic));
    for(auto id:recipe.everyTactic){
        auto record=party.character(id);
        record.tactics.fill(0);
        auto slot=record.tactics.begin();
        for(const auto& skill:content.combatCatalog()->skills){
            if(!inventory.canLearn(id,skill.first))continue;
            if(slot==record.tactics.end())break;
            *slot++=skill.first;
        }
        party.replaceRecord(id,record);
    }
    for(const auto& [id,tactics]:recipe.tactics){
        auto record=party.character(id);
        for(auto tactic:tactics)
            if(std::find(record.tactics.begin(),record.tactics.end(),tactic)==record.tactics.end()){
                const auto empty=std::find(record.tactics.begin(),record.tactics.end(),0u);
                if(empty==record.tactics.end())throw std::runtime_error("Character "+std::to_string(id)+" has no free tactic slot");
                *empty=tactic;
            }
        party.replaceRecord(id,record);
    }
    auto candidate=party.snapshot();
    if(recipe.formation){
        if(recipe.formation->size()>candidate.formation.size())throw std::runtime_error("Recipe formation exceeds the party seats");
        candidate.formation.assign(candidate.formation.size(),0);
        std::copy(recipe.formation->begin(),recipe.formation->end(),candidate.formation.begin());
        // A general recruited into the barracks while the party was full now has a seat.
        for(auto& id:candidate.barracks)
            if(std::find(candidate.formation.begin(),candidate.formation.end(),id)!=candidate.formation.end())id=0;
    }
    for(auto id:recipe.barracks){
        std::replace(candidate.formation.begin(),candidate.formation.end(),id,0u);
        candidate.rear.erase(id);
        const auto free=std::find(candidate.barracks.begin(),candidate.barracks.end(),0u);
        if(free==candidate.barracks.end())throw std::runtime_error("The barracks are full");
        *free=id;
    }
    // Without a recipe rank list the rear rank is kept, minus anyone the
    // formation or the barracks moved out of the party.
    for(auto it=candidate.rear.begin();it!=candidate.rear.end();)
        if(std::find(candidate.formation.begin(),candidate.formation.end(),*it)==candidate.formation.end())
            it=candidate.rear.erase(it);
        else ++it;
    if(recipe.rear)candidate.rear=std::set<unsigned>(recipe.rear->begin(),recipe.rear->end());
    world.commitParty(std::move(candidate));
}

// Placement, flags and the scene are field facts: they are edited on the
// checkpoint the world produced and restored through the normal loader.
std::unique_ptr<tt::WorldSession> relocate(const tt::Content& content,std::unique_ptr<tt::WorldSession> world,
                                           const Recipe& recipe){
    if(recipe.flags.empty()&&!recipe.map&&!recipe.cell&&!recipe.facing)return world;
    auto state=world->checkpoint();
    auto& field=state.at("field");
    if(!recipe.flags.empty()){
        auto& flags=field.at("progress_flags");
        for(const auto& flag:recipe.flags)
            if(std::find(flags.begin(),flags.end(),flag)==flags.end())flags.push_back(flag);
        std::sort(flags.begin(),flags.end());
    }
    if(recipe.map){
        field["map"]=*recipe.map;
        field["visual"]=*recipe.visual;
    }
    if(recipe.cell||recipe.facing){
        bool moved=false;
        for(auto& actor:state.at("scene").at("actors")){
            if(actor.at("source")!="party")continue;
            if(recipe.cell){
                actor["position"]["x"]=recipe.cell->first*int(cellPixels);
                actor["position"]["y"]=recipe.cell->second*int(cellPixels);
            }
            if(recipe.facing){
                const auto index=unsigned(*recipe.facing=="north"?tt::ActorFacing::North:*recipe.facing=="south"?tt::ActorFacing::South:
                                           *recipe.facing=="west"?tt::ActorFacing::West:tt::ActorFacing::East);
                actor["position"]["direction"]=index;
                actor["position"]["pose"]=index*tt::sceneGaitPoseCount;
            }
            moved=true;
        }
        if(!moved)throw std::runtime_error("Recipe cell or facing given while no party actor is on the scene");
    }
    world=tt::WorldSession::fromCheckpoint(content,state);
    return world;
}

void verify(const tt::Content& content,const tt::WorldSession& world,const Recipe& recipe){
    const auto& party=world.party().snapshot();
    const auto state=world.observe();
    const auto fail=[](const std::string& what){throw std::runtime_error("Forged save does not keep the recipe: "+what);};
    if(recipe.formation){
        auto wanted=*recipe.formation;
        wanted.resize(party.formation.size(),0);
        if(wanted!=party.formation)fail("formation");
    }
    if(recipe.rear&&std::set<unsigned>(recipe.rear->begin(),recipe.rear->end())!=party.rear)fail("rear rank");
    for(auto id:recipe.barracks)
        if(std::find(party.barracks.begin(),party.barracks.end(),id)==party.barracks.end())fail("barracks");
    if(recipe.level)
        for(const auto& [id,record]:party.records)if(record.level!=*recipe.level)fail("level of character "+std::to_string(id));
    for(const auto& [id,tactics]:recipe.tactics)
        for(auto tactic:tactics)
            if(std::find(party.records.at(id).tactics.begin(),party.records.at(id).tactics.end(),tactic)==
               party.records.at(id).tactics.end())fail("tactic "+std::to_string(tactic)+" of character "+std::to_string(id));
    for(auto id:recipe.everyTactic){
        std::vector<unsigned> learnable;
        const tt::Inventory inventory(content);
        for(const auto& skill:content.combatCatalog()->skills)
            if(inventory.canLearn(id,skill.first))learnable.push_back(skill.first);
        learnable.resize(std::min(learnable.size(),party.records.at(id).tactics.size()));
        if(!std::equal(learnable.begin(),learnable.end(),party.records.at(id).tactics.begin()))
            fail("every tactic of character "+std::to_string(id));
    }
    const auto& flags=state.at("progress_flags");
    for(const auto& flag:recipe.flags)
        if(std::find(flags.begin(),flags.end(),flag)==flags.end())fail("flag "+flag);
    if(recipe.map&&(state.at("map")!=*recipe.map||state.at("visual")!=*recipe.visual))fail("scene");
    if(recipe.cell||recipe.facing){
        bool placed=false;
        for(const auto& actor:state.at("actors")){
            if(actor.at("source")!="party")continue;
            const auto& position=actor.at("position");
            if(recipe.cell&&(position.at("x")!=recipe.cell->first*int(cellPixels)||
                             position.at("y")!=recipe.cell->second*int(cellPixels)))fail("cell");
            placed=true;
        }
        if(!placed)fail("party actor");
    }
}

std::string where(const tt::WorldSession& world){
    const auto state=world.observe();
    std::string cell="?";
    for(const auto& actor:state.at("actors"))
        if(actor.at("source")=="party"&&actor.at("role")=="领队")
            cell=std::to_string(actor.at("position").at("x").get<int>()/int(cellPixels))+","+
                   std::to_string(actor.at("position").at("y").get<int>()/int(cellPixels));
    return "map="+state.at("map").dump()+"/"+state.at("visual").dump()+" cell="+cell;
}

void describe(const tt::WorldSession& world){
    const auto& party=world.party().snapshot();
    std::cout<<"formation="<<tt::Json(party.formation).dump()<<" rear="<<tt::Json(party.rear).dump()
             <<" barracks="<<tt::Json(party.barracks).dump()<<'\n';
    for(const auto& [id,record]:party.records)
        std::cout<<"  id="<<id<<" level="<<record.level<<" tactics="<<tt::Json(record.tactics).dump()<<'\n';
    std::cout<<where(world)<<" canSave="<<std::boolalpha<<world.canSave()<<'\n';
}

// Plays the event the party walks into with confirm held periodically. The
// outcome is reported, never saved: a defeat is a balance finding.
int play(const tt::Content& content,const Recipe& recipe){
    auto world=tt::WorldSession::fromSave(content,tt::fs::u8path(recipe.output));
    const tt::InputAction walk=recipe.walk=="north"?tt::InputAction::North:recipe.walk=="south"?tt::InputAction::South:
                               recipe.walk=="west"?tt::InputAction::West:tt::InputAction::East;
    unsigned frames=0, idle=0, battles=0;
    bool inBattle=false;
    while(world->eventNode().empty()&&frames<walkFrames){
        world->step(tt::InputActions(walk));
        if(world->finished())return 3;
        ++frames;
    }
    if(world->eventNode().empty()){
        std::cout<<"play: no event within "<<walkFrames<<" frames, "<<where(*world)<<'\n';
        return 2;
    }
    std::cout<<"play: event "<<world->eventNode()<<" after "<<frames<<" frames\n";
    while(frames<playFrames&&idle<settledFrames){
        world->step(tt::InputActions(frames%17?tt::InputActions():tt::InputActions(tt::InputAction::Confirm)));
        ++frames;
        if(world->battling()&&!inBattle){++battles;inBattle=true;}
        else if(!world->battling()&&inBattle){inBattle=false;std::cout<<"play: battle "<<battles<<" ended\n";}
        idle=world->freeToMove()?idle+1:0;
        if(world->finished()){
            std::cout<<"play: defeated in battle "<<battles+(inBattle?1:0)<<'\n';
            return 3;
        }
    }
    if(idle<settledFrames){std::cout<<"play: event did not finish, "<<where(*world)<<'\n';return 3;}
    std::cout<<"play: event finished after "<<frames<<" frames, battles="<<battles<<", "<<where(*world)<<'\n';
    return 0;
}
}

int main(int argc,char** argv){
    if(argc!=3){std::cerr<<"Usage: tunshi_save_forge <content-dir> <recipe.json>\n";return 1;}
    try{
        const tt::Content content(tt::fs::u8path(argv[1]));
        std::ifstream input(tt::fs::u8path(argv[2]),std::ios::binary);
        if(!input)throw std::runtime_error("Cannot open recipe");
        tt::Json document;
        input>>document;
        const auto recipe=parse(document);
        auto world=recipe.base.empty()?newGame(content):tt::WorldSession::fromSave(content,tt::fs::u8path(recipe.base));
        if(!world->canSave())throw std::runtime_error("The base save does not stand in a savable field");
        applyParty(content,*world,recipe);
        world=relocate(content,std::move(world),recipe);
        if(!world->canSave())throw std::runtime_error("The forged world does not stand in a savable field");
        world->saveFile(tt::fs::u8path(recipe.output));
        auto reloaded=tt::WorldSession::fromSave(content,tt::fs::u8path(recipe.output));
        verify(content,*reloaded,recipe);
        std::cout<<"wrote "<<recipe.output<<'\n';
        describe(*reloaded);
        if(recipe.walk)return play(content,recipe);
        return 0;
    }catch(const std::exception& error){
        std::cerr<<"tunshi_save_forge failed: "<<error.what()<<'\n';
        return 1;
    }
}
