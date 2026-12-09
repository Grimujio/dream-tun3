#include "tt/scene/actors.hpp"
#include "tt/core/validated_json.hpp"

namespace tt {
Json SceneActors::encode() const {
    Json actors = Json::array();
    for(const auto& actor : state.actors) {
        const auto& position = actor.position;
        const auto visibility = actor.visibility == SceneActorVisibility::Visible  ? "visible"
                                : actor.visibility == SceneActorVisibility::Hidden ? "hidden"
                                                                                   : "blink";
        const char* source = actor.source == SceneActorSource::Party ? "party"
                             : actor.source == SceneActorSource::Map ? "map"
                                                                     : "story";
        Json direction = nullptr;
        if(position.heading) direction = facingIndex(*position.heading);
        actors.push_back({ { "name", actor.name },
                           { "role", actor.role },
                           { "layout", actor.layout },
                           { "follows_party", actor.followsParty },
                           { "visibility", visibility },
                           { "source", source },
                           { "reference",
                             { { "kind", actor.reference.kind == SceneActorKind::Character ? "character" : "npc" },
                               { "id", actor.reference.id } } },
                           { "position",
                             { { "x", position.x },
                               { "y", position.y },
                               { "pose", position.pose() },
                               { "direction", direction },
                               { "conversation", position.conversation } } },
                           { "lifetime", actor.lifetime == SceneActorLifetime::Layout ? "layout" : "transient" } });
    }
    return { { "format", "tunshi.scene-actors" }, { "version", 3 }, { "actors", actors } };
}
void SceneActors::decode(const Json& document) {
    using json_checks::bounded;
    using json_checks::requiredFields;
    requiredFields(document, { "format", "version", "actors" });
    if(document.at("format") != "tunshi.scene-actors" || bounded(document.at("version"), 3) != 3)
        throw std::runtime_error("Unsupported scene actor format/version");
    const auto& actors = document.at("actors");
    if(!actors.is_array() || actors.size() > 65536)
        throw std::runtime_error("Scene instance count outside supported range");
    SceneActorSnapshot candidate;
    const auto coordinate = [](const Json& value) {
        if(!value.is_number_integer() || value < -1048576 || value > 1048576)
            throw std::runtime_error("Invalid scene coordinate");
        return value.get<int>();
    };
    for(const auto& row : actors) {
        requiredFields(row, { "name", "role", "layout", "follows_party", "visibility", "source", "reference",
                              "position", "lifetime" });
        const auto& reference = row.at("reference");
        requiredFields(reference, { "kind", "id" });
        SceneActor actor;
        actor.name = row.at("name").get<std::string>();
        actor.role = row.at("role").get<std::string>();
        actor.layout = row.at("layout").get<std::string>();
        if(!row.at("follows_party").is_boolean()) throw std::runtime_error("Invalid scene following policy");
        actor.followsParty = row.at("follows_party").get<bool>();
        actor.reference.id = unsigned(bounded(reference.at("id"), 0xffffffff));
        if(reference.at("kind") == "character")
            actor.reference.kind = SceneActorKind::Character;
        else if(reference.at("kind") == "npc")
            actor.reference.kind = SceneActorKind::Npc;
        else
            throw std::runtime_error("Unknown scene actor reference kind");
        if(row.at("lifetime") == "layout")
            actor.lifetime = SceneActorLifetime::Layout;
        else if(row.at("lifetime") == "transient")
            actor.lifetime = SceneActorLifetime::Transient;
        else
            throw std::runtime_error("Unknown scene actor lifetime");
        if(row.at("source") == "party")
            actor.source = SceneActorSource::Party;
        else if(row.at("source") == "map")
            actor.source = SceneActorSource::Map;
        else if(row.at("source") == "story")
            actor.source = SceneActorSource::Story;
        else
            throw std::runtime_error("Unknown scene actor source");
        if(row.at("visibility") == "visible")
            actor.visibility = SceneActorVisibility::Visible;
        else if(row.at("visibility") == "hidden")
            actor.visibility = SceneActorVisibility::Hidden;
        else if(row.at("visibility") == "blink")
            actor.visibility = SceneActorVisibility::Blink;
        else
            throw std::runtime_error("Unknown scene actor visibility");
        const auto& position = row.at("position");
        requiredFields(position, { "x", "y", "pose", "direction", "conversation" });
        actor.position.x = coordinate(position.at("x"));
        actor.position.y = coordinate(position.at("y"));
        actor.position.setPose(uint8_t(bounded(position.at("pose"), 16)));
        if(!position.at("direction").is_null())
            actor.position.heading = facingFromIndex(bounded(position.at("direction"), 255));
        actor.position.conversation = position.at("conversation").get<std::string>();
        candidate.actors.push_back(std::move(actor));
    }
    restore(std::move(candidate));
}
}
