#include "tt/content/character_resources.hpp"
#include "tt/core/validated_json.hpp"

namespace tt {
namespace {
WorldMotionFrames decodeMotion(const Json& profile) {
    WorldMotionFrames motion;
    constexpr std::array directions = { "north", "south", "west", "east" };
    for(size_t i = 0; i < directions.size(); ++i) {
        auto& sequence = motion.walk[i];
        sequence = profile.at("walk").at(directions[i]).get<std::vector<std::string>>();
        if(sequence.empty()) throw std::runtime_error("Empty world walk sequence");
    }
    motion.jump = profile.at("jump").get<std::string>();
    if(motion.jump.empty()) throw std::runtime_error("Missing world jump frame");
    return motion;
}
}

CharacterResources::CharacterResources(const Content& content)
    :bundle(content),document(bundle.jsonDocument("character_packages.json")){
    if(document->at("schema")!=3)throw std::runtime_error("Unsupported character registry schema");
}
std::string CharacterResources::statusIconsFile() const {
    return document->value("status_icons",std::string{});
}

std::shared_ptr<const CharacterWorldAssets> CharacterResources::worldAssets() const {
    const std::lock_guard<std::mutex> lock(worldAssetsMutex);
    if(worldAssetsCache) return worldAssetsCache;
    const auto layouts = json("npcs/layouts.json");
    if(layouts->at("schema") != 2 || !layouts->at("profiles").is_object() || layouts->at("profiles").empty())
        throw std::runtime_error("Invalid NPC layouts");
    auto decoded = std::make_shared<CharacterWorldAssets>();
    const auto motion = json("npcs/world-motion.json");
    if(motion->at("schema") != 1 || !motion->at("characters").is_object())
        throw std::runtime_error("Invalid world motion profiles");
    decoded->defaultMotion = decodeMotion(motion->at("default"));
    std::map<std::string, WorldMotionFrames> overrides;
    for(const auto& profile : motion->at("characters").items())
        overrides.emplace(profile.key(), decodeMotion(profile.value()));
    decoded->defaultNpcProfile = layouts->at("default").get<std::string>();
    for(const auto& profile : layouts->at("profiles").items()) {
        const auto& poses = profile.value();
        std::array<NpcLayoutPose, 17> parsed{};
        if(!poses.is_array() || poses.size() != parsed.size()) throw std::runtime_error("Invalid NPC layout poses");
        for(size_t index = 0; index < parsed.size(); ++index) {
            const auto& row = poses.at(index);
            parsed[index] = { row.at("x").get<int>(),
                              row.at("y").get<int>(),
                              uint8_t(json_checks::bounded(row.at("palette"), 3)),
                              row.at("flip_x").get<bool>(),
                              row.at("flip_y").get<bool>(),
                              row.at("priority").get<bool>() };
        }
        decoded->npcProfiles.emplace(profile.key(), parsed);
    }
    if(!decoded->npcProfiles.count(decoded->defaultNpcProfile)) throw std::runtime_error("Unknown default NPC layout");
    const auto& bindings = presentations();
    for(const auto& character : characters()) {
        const auto id = unsigned(json_checks::positive(character.at("id"), UINT32_MAX));
        const auto& presentation = character.at("presentation").get_ref<const std::string&>();
        const auto& file = bindings.at(presentation).at("world").at("file").get_ref<const std::string&>();
        if(!decoded->characterFiles.emplace(id, file).second)
            throw std::runtime_error("Duplicate character world presentation");
        if(const auto found = overrides.find(presentation); found != overrides.end())
            decoded->characterMotion.emplace(id, found->second);
    }
    worldAssetsCache = std::move(decoded);
    return worldAssetsCache;
}
}
