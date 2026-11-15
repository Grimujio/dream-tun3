#include "tt/story/campaign.hpp"
#include "tt/story/event_schema.hpp"
#include "tt/story/runtime.hpp"
#include "tt/scene/ensemble.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/story/npc_conversations.hpp"
#include "tt/scene/reaction.hpp"
#include <algorithm>
#include <functional>
#include <cstdio>

namespace tt {
namespace {
using json_checks::bounded;
void label(const std::string& text){
    if(text.empty()||text.size()>512||std::any_of(text.begin(),text.end(),[](unsigned char c){return c<32;}))throw std::runtime_error("Invalid campaign name");
}
}
namespace {
void validateCampaignItem(const Json& value,const OriginalInventory& inventory){
        const unsigned id=unsigned(bounded(value,inventory.definitions.at("types").size()-1));
        if(!id)throw std::runtime_error("Invalid campaign item identity");
        const auto registered=inventory.definitions.value("resource_item_ids",Json::array());
        if(id>368&&std::find(registered.begin(),registered.end(),Json(id))==registered.end())throw std::runtime_error("Unregistered campaign reward item");
    }
}
void validateCampaignCondition(const Json& query,const Json& initial,const OriginalCharacterCatalog& catalog,const OriginalInventory& inventory,unsigned depth){
        if(depth>8)throw std::runtime_error("Campaign condition nesting limit");
        if(query.is_boolean())return;
        if(!query.is_object()||query.size()!=1)throw std::runtime_error("Invalid campaign condition");
        const auto row=query.begin();const auto& op=row.key();const auto& value=row.value();
        if(op=="state"){
            if(value.contains("equals")==value.contains("at_least"))throw std::runtime_error("State condition needs one comparison");
            const char* comparison=value.contains("equals")?"equals":"at_least";
            json_checks::fields(value,{"name",comparison});
            if(!initial.contains(value.at("name").get<std::string>()))throw std::runtime_error("Unknown campaign state");
            bounded(value.at(comparison),65535);
        }else if(op=="item"){
            json_checks::fields(value,{"id","at_least"});const auto id=bounded(value.at("id"),inventory.definitions.at("types").size()-1);
            validateCampaignItem(value.at("id"),inventory);
            if(!id||!bounded(value.at("at_least"),65535))throw std::runtime_error("Invalid campaign item condition");
        }else if(op=="owned"||op=="active"||op=="in_formation")catalog.at(unsigned(bounded(value,255)));
        else if(op=="not")validateCampaignCondition(value,initial,catalog,inventory,depth+1);
        else if((op=="all"||op=="any")&&value.is_array()&&!value.empty()&&value.size()<=16){for(const auto& child:value)validateCampaignCondition(child,initial,catalog,inventory,depth+1);}
        else throw std::runtime_error("Unknown campaign condition");
    }
void Campaign::load(const Content& content,const OriginalCharacterCatalog& catalog,const OriginalInventory& inventory,Json& graph){
    Json npcState=Json::object();
    const auto validateGraph=[&](const Json& extra){
        const auto edge=[&](const Json& target){if(!target.is_string()||(!graph.at("nodes").contains(target.get<std::string>())&&!extra.contains(target.get<std::string>())))throw std::runtime_error("Unlinked world event reference");};
        for(const auto& node:graph.at("nodes")){
            for(const char* key:{"next","yes","no","success","failure"})if(node.contains(key))edge(node.at(key));
            if(node.contains("outcomes"))for(const auto& target:node.at("outcomes"))edge(target);
            if(node.at("op")=="select")for(const auto& target:node.at("targets"))edge(target);
            if(node.at("op")=="reaction")reactionKind(node.at("effect"));
        }
        for(const auto& region:graph.at("entries"))for(const auto& target:region)edge(target);
        edge(graph.at("system_battle"));
        validateNpcConversations(content,graph,extra);
    };
    const ResourceBundle resources(content.root);
    if(!resources.contains("story_campaign.json")){validateGraph(Json::object());definition=Json::object();reset();return;}
    const auto npcScenes=resources.json("npc_scenes.json");
    auto document=resources.json("story_campaign.json");
    json_checks::fields(document,{"schema","nodes","state","triggers","font","sources"});
    if(bounded(document.at("schema"),2)!=2)throw std::runtime_error("Unsupported campaign schema");
    const auto& nodes=document.at("nodes");const auto& initial=document.at("state");const auto& triggers=document.at("triggers");
    if(!nodes.is_object()||nodes.size()>65536||!initial.is_object()||initial.size()>4096||!triggers.is_array()||triggers.size()>4096)throw std::runtime_error("Campaign table outside supported range");
    npcState=initial;
    for(const auto& entry:initial.items()){label(entry.key());bounded(entry.value(),65535);}
    const auto itemReference=[&](const Json& value){validateCampaignItem(value,inventory);};
    const auto membersReference=[&](const Json& members,size_t capacity,bool compact){
        if(!members.is_array()||members.size()!=capacity||members.at(0)==0)throw std::runtime_error("Invalid event party layout");
        std::set<unsigned> used;bool gap=false;
        for(const auto& member:members){const auto id=unsigned(bounded(member,255));if(!id){gap=true;continue;}
            catalog.at(id);if(!used.insert(id).second||(compact&&gap))throw std::runtime_error("Duplicate or noncompact event party member");}
    };
    const auto condition=[&](const Json& query,unsigned depth){validateCampaignCondition(query,initial,catalog,inventory,depth);};
    Json resourceCatalogs=Json::object();
    const auto resourceDocument=[&](const std::string& file,unsigned schema)->const Json&{
        if(!resourceCatalogs.contains(file)){
            auto data=resources.json(file);
            resourceCatalogs[file]=std::move(data);
        }
        if(resourceCatalogs.at(file).at("schema")!=schema)throw std::runtime_error("Unsupported event resource schema: "+file);
        return resourceCatalogs.at(file);
    };
    auto edge=[&](const Json& target){if(!target.is_string()||(!nodes.contains(target.get<std::string>())&&!graph.at("nodes").contains(target.get<std::string>())))throw std::runtime_error("Unknown campaign event step");};
    std::map<std::string,Json> actorReferences;
    for(const auto& entry:nodes.items()){
        label(entry.key());const bool mainline=graph.at("nodes").contains(entry.key());
        if(mainline&&graph.at("nodes").at(entry.key())!=entry.value())throw std::runtime_error("Campaign node replaces existing mainline node");
        const auto& node=entry.value();const auto op=validateEventNodeShape(node);
        if(op=="message"){
            const auto key=node.at("dialogue").get<std::string>();label(key);
            if(!graph.at("dialogues").contains(key))throw std::runtime_error("Unknown campaign dialogue: "+key);
            if(node.contains("choice")&&!node.at("choice").is_boolean())throw std::runtime_error("Invalid message choice switch");
        }
        for(const char* key:{"next","yes","no","success","failure"})if(node.contains(key))edge(node.at(key));
        if(op!="end"&&op!="select")edge(node.at("next"));
        if(op=="condition"){condition(node.at("when"),0);edge(node.at("yes"));edge(node.at("no"));}
        if(op=="cast_actors"){
            SceneActors preview(catalog);placeSceneActors(preview,node.at("operations"));
            for(const auto& action:node.at("operations")){
                const auto actor=action.at("actor").get<std::string>();const auto& reference=action.at("reference");
                if(actorReferences.count(actor)&&actorReferences.at(actor)!=reference)throw std::runtime_error("Inconsistent campaign actor reference: "+actor);
                actorReferences[actor]=reference;
            }
        }
        if(op=="set_variable"||op=="increment_variable"){
            if(!initial.contains(node.at("key").get<std::string>()))throw std::runtime_error("Unknown campaign variable");
            bounded(node.at("value"),65535);
        }
        if(op=="grant_item"){
            itemReference(node.at("value"));
            edge(node.at("success"));edge(node.at("failure"));
        }
        if(op=="reward"||op=="treasure"||op=="select_party_tactic"){
            const unsigned argument=unsigned(bounded(node.at("value"),65535)),id=argument&4095,kind=argument&0xf000;
            if(kind!=0x1000&&kind!=0x2000&&kind!=0x4000&&kind!=0x8000)throw std::runtime_error("Invalid campaign reward kind");
            if((kind==0x1000&&(!id||id>=inventory.definitions.at("types").size()))
               ||(kind==0x2000&&(!id||id>=inventory.definitions.at("tactic_names").size()))
               ||(kind==0x4000&&id>=inventory.definitions.at("cash_rewards").size())
               ||(kind==0x8000&&(!id||id>9)))throw std::runtime_error("Campaign reward reference outside resources");
            if(kind==0x1000)itemReference(id);
            if(op=="reward"&&!node.at("from_backup").is_boolean())throw std::runtime_error("Invalid reward formation policy");
            const bool backup=op=="select_party_tactic"||(op=="reward"&&node.at("from_backup").get<bool>());
            if(backup&&kind!=0x2000)throw std::runtime_error("Remembered formation reward must be a tactic");
        }
        if(op=="wait")bounded(node.at("value"),65535);
        if(op=="battle"){
            if(node.contains("participants"))membersReference(node.at("participants"),4,true);
            const auto argument=bounded(node.at("value"),65535);
            if(argument!=65535){
                const auto& combat=resourceDocument("original_combat.json",1);const auto kind=argument&255;
                if(kind>=combat.at("formation_choice_counts").size())throw std::runtime_error("Event battle kind outside rules");
                const auto& formations=combat.at("formations").at("formations");
                if(std::none_of(formations.begin(),formations.end(),[&](const Json& row){return row.at("kind")==kind;}))throw std::runtime_error("Missing event battle formation");
            }
            if(node.contains("outcomes")){json_checks::fields(node.at("outcomes"),{"victory","defeat"});for(const auto& target:node.at("outcomes"))edge(target);}
        }
        if(op=="music"){
            const auto command=bounded(node.at("value"),32767);const auto& tracks=resourceDocument("assets/audio/manifest.json",2).at("tracks");
            const auto track=std::find_if(tracks.begin(),tracks.end(),[&](const Json& row){return row.at("command")==command;});
            if(track==tracks.end())throw std::runtime_error("Missing event music track");
            const auto file=fs::u8path(track->at("file").get<std::string>());
            if(file.empty()||file.filename()!=file)throw std::runtime_error("Invalid event music score name");
            resourceDocument("assets/audio/"+file.generic_u8string(),2);
        }
        if(op=="sound"){
            const auto command=bounded(node.at("value"),65535);
            if(!(command&0x8000)||(command&32767)>=resourceDocument("original_psg.json",2).at("commands").size())throw std::runtime_error("Event sound command outside resources");
        }
        if(op=="shop"&&bounded(node.at("value"),65535)>=inventory.definitions.at("catalogs").size())throw std::runtime_error("Event shop catalog outside resources");
        if(op=="full_screen_message"&&!resourceDocument("original_narration.json",1).at("messages").contains(std::to_string(bounded(node.at("value"),65535))))throw std::runtime_error("Missing event narration resource");
        if(op=="recruit_character"){catalog.at(unsigned(bounded(node.at("value"),255)));if(!node.at("inherit_leader").is_boolean())throw std::runtime_error("Invalid campaign recruitment policy");}
        if(op=="set_formation"||op=="assemble_formation")membersReference(node.at("members"),8,false);
        if(op=="assemble_formation"){
            const auto& retained=node.at("retain");
            if(!retained.is_array()||retained.size()>8)throw std::runtime_error("Invalid retained formation members");
            std::set<unsigned> seen;
            for(const auto& member:retained){const auto id=unsigned(bounded(member,255));catalog.at(id);if(!seen.insert(id).second)throw std::runtime_error("Duplicate retained formation member");}
        }
        if(op=="field_wave"){
            const auto mode=node.at("mode").get<std::string>();
            if(mode!="off"&&mode!="grow"&&mode!="shrink")throw std::runtime_error("Invalid field wave mode");
        }
        if((op=="palette_pulse"||op=="screen_overlay"||op=="scene_sequence")&&!node.at("enabled").is_boolean())throw std::runtime_error("Invalid effect switch");
        if(op=="scene_sequence")bounded(node.at("phase"),30);
        if(op=="scene_object"||op=="toggle_scene_object"){
            const auto id=node.at("object").get<std::string>();label(id);
            if(op=="scene_object"&&!node.at("visible").is_boolean())throw std::runtime_error("Invalid scene object visibility");
            const auto& definitions=resourceDocument("original_decorations.json",2);
            const auto& objects=definitions.at("objects");
            const auto found=std::find_if(objects.begin(),objects.end(),[&](const Json& row){return row.at("name")==id;});
            if(found==objects.end())throw std::runtime_error("Unknown scene object: "+id);
            const auto& object=*found;
            if(!definitions.at("frames").contains(std::to_string(bounded(object.at("frame"),65535))))throw std::runtime_error("Missing scene object frame");
            bounded(object.at("map"),65535);
        }
        if(op=="scene_overlay"){
            const auto kind=node.at("kind").get<std::string>();
            if(kind!="none"&&kind!="door"&&kind!="exit")throw std::runtime_error("Unknown scene overlay kind");
            if(kind!="none")resources.bytes(std::string("assets/effects/")+(kind=="door"?"14.bin":"17.bin"));
        }
        if(op=="falling_effect"){
            const auto& delays=graph.at("falling_effect_delays");
            if(!delays.is_array()||delays.size()!=25)throw std::runtime_error("Invalid falling effect delays");
            for(const auto& delay:delays)bounded(delay,60);
        }
        if(op=="fade_settings"){
            const auto mask=bounded(node.at("mask"),15),rate=bounded(node.at("rate"),255);
            if(!mask||((rate+1)&rate))throw std::runtime_error("Invalid fade palette banks/interval");
        }
        if(op=="walk_leader"){
            bounded(node.at("x"),255);bounded(node.at("y"),255);const auto speed=bounded(node.at("speed"),4);
            if(speed!=1&&speed!=2&&speed!=4)throw std::runtime_error("Invalid leader walk speed");
            if(node.contains("followers")){
                const auto& followers=node.at("followers");
                std::set<unsigned> seen;
                if(!followers.is_array()||followers.size()>7)throw std::runtime_error("Invalid walk follower list");
                for(const auto& follower:followers){
                    const auto id=unsigned(bounded(follower,255));
                    if(!id||!seen.insert(id).second)throw std::runtime_error("Invalid or duplicate walk follower");
                    catalog.at(id);
                }
            }
        }
        if(op=="pan_camera"){
            if(node.at("policy")!="start"&&node.at("policy")!="retarget")throw std::runtime_error("Invalid camera pan policy");
            bounded(node.at("x"),255);bounded(node.at("y"),255);const auto speed=bounded(node.at("speed"),4);
            if((speed!=0&&speed!=1&&speed!=2&&speed!=4)||!node.at("asynchronous").is_boolean())throw std::runtime_error("Invalid authored camera controls");
        }
        if(op=="prepare_scene"){
            const auto map=bounded(node.at("map"),65535),visual=bounded(node.at("visual"),65535);char buffer[32];std::snprintf(buffer,sizeof buffer,"%04X_%04X",unsigned(map),unsigned(visual));
            resources.path(std::string("assets/scenes/")+buffer+"/metadata.bin");
        }
        if(op=="select"){
            if(!node.at("targets").is_object()||node.at("targets").empty())throw std::runtime_error("Invalid campaign choice targets");
            for(const auto& target:node.at("targets"))edge(target);
        }
        if(op=="dialogue"){
            const auto& segments=node.at("profile").at("segments");if(!segments.is_array()||segments.empty()||segments.size()>64)throw std::runtime_error("Invalid campaign dialogue");
            for(size_t i=0;i<segments.size();++i){const auto& segment=segments[i];
                if(segment.contains("speaker_id")){const auto speaker=unsigned(bounded(segment.at("speaker_id"),255));if(speaker)catalog.at(speaker);}
                const auto end=bounded(segment.at("end_event"),255);if(end!=(i+1<segments.size()?255u:0u)&&!(i+1==segments.size()&&end==78))throw std::runtime_error("Invalid campaign dialogue callback");
                if(!segment.at("tokens").is_array()||segment.at("tokens").size()>65535)throw std::runtime_error("Invalid campaign dialogue tokens");
                for(const auto& token:segment.at("tokens")){const auto type=token.at("type").get<std::string>();
                    if(type=="authored_glyph")content.dialogueGlyphRows(unsigned(bounded(token.at("value"),0x11ffff)));
                    else if(type=="speed")bounded(token.at("value"),255);
                    else if(type!="newline"&&type!="ink_toggle")throw std::runtime_error("Unknown campaign dialogue token");}
            }
        }
    }
    for(const auto& node:nodes)if(node.at("op")=="move_actors"||node.at("op")=="actor_reaction"||node.at("op")=="actor_state"||node.at("op")=="release_actors"){
        const bool movement=node.at("op")=="move_actors",stateEdit=node.at("op")=="actor_state",release=node.at("op")=="release_actors";
        if(movement)namedSceneMotionOptions(node);else if(!stateEdit&&!release)reactionKind(node.at("effect"));
        const auto space=movement?node.at("space").get<std::string>():std::string();
        const auto& targets=node.at("targets");
        if(!targets.is_array()||targets.empty()||targets.size()>65536)throw std::runtime_error("Named movement batch outside capacity");
        std::set<std::string> names;
        for(const auto& target:targets){
            validateEventTargetShape(target,node.at("op").get<std::string>());
            const auto actor=target.at("actor").get<std::string>();
            if(!names.insert(actor).second)throw std::runtime_error("Duplicate named movement actor: "+actor);
            Json reference;
            if(target.contains("lifetime")){
                if(release)throw std::runtime_error("Cannot release a placed NPC as a transient actor");
                if(target.at("lifetime")!="layout")throw std::runtime_error("Unsupported existing movement actor lifetime");
                reference=target.at("reference");json_checks::fields(reference,{"kind","id"});
                const auto id=bounded(reference.at("id"),49);
                if(reference.at("kind")!="npc"||!id)throw std::runtime_error("Invalid existing NPC movement reference");
                bool declared=false;
                for(const auto& map:npcScenes.at("maps"))for(const auto& npc:map.at("actors"))
                    if(npc.at("name")==actor&&npc.at("graphic")==id)declared=true;
                if(!declared)throw std::runtime_error("Unknown placed NPC movement actor: "+actor);
            }else{
                if(target.contains("reference")||!actorReferences.count(actor))throw std::runtime_error("Unknown named movement actor: "+actor);
                reference=actorReferences.at(actor);
            }
            if(release)json_checks::fields(target,{"actor"});
            if(stateEdit){
                const auto position=namedActorPosition(target);
                if(reference.at("kind")=="npc"&&reference.at("id")>7&&position.pose==16)throw std::runtime_error("NPC state pose outside resource layout");
            }
            if(movement){
                const auto& at=target.at("position");
                if(!at.is_array()||at.size()!=3)throw std::runtime_error("Named movement needs x, y and pose");
                if(space=="grid"){
                    for(size_t axis=0;axis<2;++axis)if(!at[axis].is_number_integer()||at[axis]<-32768||at[axis]>32768)throw std::runtime_error("Scene grid coordinate outside supported range");
                }
                else namedActorPosition({{"position",Json::array({at[0],at[1]})}});
                const auto pose=bounded(at[2],16);
                if(reference.at("kind")=="npc"&&reference.at("id")>7&&pose==16)throw std::runtime_error("NPC movement pose outside resource layout");
            }
        }
    }
    std::set<std::string> names;Json previousTriggers=Json::array();
    for(const auto& trigger:triggers){
        const auto name=trigger.at("name").get<std::string>();label(name);if(!names.insert(name).second)throw std::runtime_error("Duplicate campaign trigger");
        const auto on=trigger.at("on").get<std::string>();if(on!="ready"&&on!="step"&&on!="interact")throw std::runtime_error("Unknown campaign trigger kind");
        bounded(trigger.at("map"),65535);bounded(trigger.at("order"),65535);edge(trigger.at("entry"));condition(trigger.at("when"),0);
        if(!trigger.at("once").is_boolean())throw std::runtime_error("Invalid campaign repeat policy");
        if(trigger.contains("at")){const auto& at=trigger.at("at");if(!at.is_array()||at.size()!=2)throw std::runtime_error("Invalid campaign trigger position");for(const auto& coordinate:at)bounded(coordinate,255);}
        else if(on!="ready")throw std::runtime_error("Spatial campaign trigger needs a position");
        for(const auto& previous:previousTriggers)
            if(previous.at("on")==trigger.at("on")&&previous.at("map")==trigger.at("map")&&previous.at("order")==trigger.at("order")
               &&(!previous.contains("at")||!trigger.contains("at")||previous.at("at")==trigger.at("at")))throw std::runtime_error("Ambiguous campaign trigger priority");
        previousTriggers.push_back(trigger);
    }
    validateGraph(nodes);
    auto candidate=graph;for(const auto& entry:nodes.items())candidate["nodes"][entry.key()]=entry.value();
    std::sort(document["triggers"].begin(),document["triggers"].end(),[](const Json& a,const Json& b){return a.at("order")==b.at("order")?a.at("name")<b.at("name"):a.at("order")<b.at("order");});
    definition=std::move(document);graph=std::move(candidate);reset();
}
void Campaign::reset(){values=enabled()?definition.at("state"):Json::object();consumed.clear();}
bool Campaign::matches(const Json& query,const PartyRoster& party,const OriginalInventory& inventory) const {
    if(query.is_boolean())return query.get<bool>();
    const auto row=query.begin();const auto& op=row.key();const auto& value=row.value();
    if(op=="state"){
        const auto current=values.at(value.at("name").get<std::string>()).get<unsigned>();
        return value.contains("equals")?current==value.at("equals").get<unsigned>():current>=value.at("at_least").get<unsigned>();
    }
    if(op=="item")return inventory.quantity(value.at("id"))>=value.at("at_least").get<unsigned>();
    if(op=="not")return !matches(value,party,inventory);
    if(op=="all"||op=="any"){const bool all=op=="all";for(const auto& child:value)if(matches(child,party,inventory)!=all)return !all;return all;}
    return StoryRuntime::matches(query,party);
}
void Campaign::set(const std::string& key,unsigned value){if(!values.contains(key)||value>65535)throw std::runtime_error("Unknown/out-of-range campaign state");values[key]=value;}
void Campaign::increment(const std::string& key,unsigned amount){
    if(!values.contains(key)||amount>65535)throw std::runtime_error("Unknown/out-of-range campaign increment");
    const auto current=values.at(key).get<unsigned>();
    if(amount>65535-current)throw std::runtime_error("Campaign counter overflow: "+key);
    values[key]=current+amount;
}
std::string Campaign::trigger(const std::string& on,unsigned map,int x,int y,const PartyRoster& party,const OriginalInventory& inventory){
    if(!enabled())return {};
    for(const auto& row:definition.at("triggers")){
        const auto key=row.at("name").get<std::string>();
        if(row.at("on")!=on||row.at("map")!=map||(row.at("once").get<bool>()&&consumed.count(key))||!matches(row.at("when"),party,inventory))continue;
        if(row.contains("at")&&(row.at("at")[0]!=x||row.at("at")[1]!=y))continue;
        if(row.at("once").get<bool>())consumed.insert(key);
        return row.at("entry");
    }
    return {};
}
Json Campaign::encode() const {return {{"version",1},{"state",values},{"consumed",consumed}};}
void Campaign::restore(const Json& state){
    json_checks::fields(state,{"version","state","consumed"});if(state.at("version")!=1)throw std::runtime_error("Unknown campaign checkpoint version");
    const auto& candidate=state.at("state");if(!candidate.is_object()||candidate.size()!=values.size())throw std::runtime_error("Campaign state table mismatch");
    for(const auto& entry:candidate.items()){if(!values.contains(entry.key()))throw std::runtime_error("Unknown campaign state in save");bounded(entry.value(),65535);}
    std::set<std::string> known,restored;for(const auto& trigger:definition.value("triggers",Json::array()))if(trigger.at("once").get<bool>())known.insert(trigger.at("name"));
    if(!state.at("consumed").is_array()||state.at("consumed").size()>known.size())throw std::runtime_error("Invalid campaign trigger checkpoint");
    for(const auto& trigger:state.at("consumed")){const auto key=trigger.get<std::string>();if(!known.count(key)||!restored.insert(key).second)throw std::runtime_error("Unknown/duplicate consumed campaign trigger");}
    values=candidate;consumed=std::move(restored);
}
}
