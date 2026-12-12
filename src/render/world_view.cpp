#include "tt/render/world_view.hpp"
#include "tt/render/pixel_ops.hpp"
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace tt {
namespace {
std::string hex(unsigned id){std::ostringstream out;out<<std::uppercase<<std::hex<<std::setw(2)<<std::setfill('0')<<id;return out.str();}
}
WorldView::WorldView(const Content& content):resources(content.characterResources()){
    const auto& layouts = resources->json("npcs/layouts.json");
    if(layouts->at("schema")!=2 || !layouts->at("profiles").is_object() || layouts->at("profiles").empty()
       || !layouts->at("profiles").contains(layouts->at("default").get<std::string>()))throw std::runtime_error("Invalid NPC layouts");
    defaultNpcProfile=layouts->at("default").get<std::string>();
    for(const auto& profile:layouts->at("profiles").items()){
        const auto& poses=profile.value();
        if(poses.size()!=17)throw std::runtime_error("Invalid NPC layout poses");
        std::array<NpcLayoutPose,17> parsed{};
        for(size_t index=0;index<parsed.size();++index){
            const auto& row=poses.at(index);
            row.at("x").get<int>();row.at("y").get<int>();
            if(!row.at("flip_x").is_boolean()||!row.at("flip_y").is_boolean()||!row.at("priority").is_boolean()
               ||row.at("palette").get<unsigned>()>3)throw std::runtime_error("Invalid NPC layout geometry");
            parsed[index].x=row.at("x").get<int>();
            parsed[index].y=row.at("y").get<int>();
            parsed[index].palette=uint8_t(row.at("palette").get<unsigned>());
            parsed[index].flipX=row.at("flip_x").get<bool>();
            parsed[index].flipY=row.at("flip_y").get<bool>();
            parsed[index].priority=row.at("priority").get<bool>();
        }
        npcProfiles.emplace(profile.key(),parsed);
    }
    // Character art is addressed by character identity, not by scene role.
    const auto& presentations=resources->presentations();
    for(const auto& character:resources->characters()){
        const unsigned id=character.at("id");
        characterWorldFiles.emplace(id,presentations.at(character.at("presentation").get<std::string>()).at("world").at("file").get<std::string>());
    }
}
Palette WorldView::palette(const Scene& scene) { return scene.palette; }
std::vector<uint32_t> WorldView::render(const Scene& source,const SceneActors& actors,const WorldViewOptions& options) const{
    std::vector<uint32_t> pixels;
    renderInto(pixels, source, actors, options);
    return pixels;
}
void WorldView::renderInto(std::vector<uint32_t>& out, const Scene& source, const SceneActors& actors,
                           const WorldViewOptions& options) const {
    renderBackgroundInto(out, source, options);
    drawActors(out, source, actors, options);
}
std::vector<uint32_t> WorldView::renderBackground(const Scene& source,const WorldViewOptions& options) const{
    std::vector<uint32_t> pixels;
    renderBackgroundInto(pixels, source, options);
    return pixels;
}
void WorldView::renderBackgroundInto(std::vector<uint32_t>& out, const Scene& source,
                                     const WorldViewOptions& options) const {
    options.validate();
    source.renderInto(out, options.cameraX, options.cameraY, options.viewport.width, options.viewport.height,
                      &options.palette, options.wave);
}
void WorldView::drawActors(std::vector<uint32_t>& pixels,const Scene& scene,const SceneActors& actors,const WorldViewOptions& options,
                           std::vector<int>* actorDepth) const{
    drawActorList(pixels, scene, actors.snapshot(), nullptr, options, actorDepth);
}
void WorldView::drawActors(std::vector<uint32_t>& pixels, const Scene& scene, const SceneActors& actors,
                           const std::vector<uint8_t>& mask, const WorldViewOptions& options,
                           std::vector<int>* actorDepth) const {
    if(mask.size() != actors.snapshot().actors.size()) throw std::runtime_error("Invalid actor presentation mask");
    drawActorList(pixels, scene, actors.snapshot(), &mask, options, actorDepth);
}
const SpriteBank& WorldView::actorBank(const SceneActor& actor) const {
    const bool character = actor.reference.kind == SceneActorKind::Character;
    auto& banks = character ? characterBanks : npcBanks;
    const auto cached = banks.find(actor.reference.id);
    if(cached != banks.end()) return *cached->second;
    std::string file;
    if(character) {
        const auto found = characterWorldFiles.find(actor.reference.id);
        if(found == characterWorldFiles.end())
            throw std::runtime_error("Missing world character presentation: " + actor.name);
        file = found->second;
    } else {
        file = "npcs/" + hex(actor.reference.id) + "/world.json";
    }
    auto images = characterImages.find(file);
    if(images == characterImages.end()) images = characterImages.emplace(file, SpriteBank(*resources, file)).first;
    banks.emplace(actor.reference.id, &images->second);
    return images->second;
}
const SpriteFrame& WorldView::actorFrame(const SpriteBank& bank, uint8_t pose) const {
    auto& frames = actorFrames[&bank];
    if(!frames[pose]) frames[pose] = &bank.frame(std::to_string(unsigned(pose)));
    return *frames[pose];
}
void WorldView::drawActorList(std::vector<uint32_t>& pixels, const Scene& scene, const SceneActorSnapshot& snapshot,
                              const std::vector<uint8_t>* mask, const WorldViewOptions& options,
                              std::vector<int>* actorDepth) const {
    options.validate();
    const auto viewport = options.viewport;
    if(pixels.size() != viewport.pixels()) throw std::runtime_error("Invalid world composition surface");
    if(actorDepth && actorDepth->size() != pixels.size()) throw std::runtime_error("Invalid actor depth buffer");
    auto priority=[&](int x,int y){
        int wx=x+options.cameraX,wy=y+options.cameraY;
        if(options.wave) wx -= options.wave[y];
        return scene.hasForegroundPixel(wx,wy);
    };
    // Earlier declarations win sprite overlap.
    const auto& declared = snapshot.actors;
    auto& colors = paletteScratch;
    for(size_t index = declared.size(); index-- > 0;) {
        if(mask && !(*mask)[index]) continue;
        const auto& actor = declared[index];
        if(actor.visibility==SceneActorVisibility::Hidden
           || (actor.visibility==SceneActorVisibility::Blink && !(options.frame&1)))continue;
        const bool character=actor.reference.kind==SceneActorKind::Character;
        const auto pose = actor.position.pose();
        const auto& images = actorBank(actor);
        const NpcLayoutPose* layout=nullptr;
        if(!character){
            const auto profile=actor.layout.empty()?defaultNpcProfile:actor.layout;
            const auto profiles=npcProfiles.find(profile);
            if(profiles==npcProfiles.end())throw std::runtime_error("Unknown NPC layout profile: "+profile);
            if(pose>=profiles->second.size())throw std::out_of_range("NPC layout pose out of range");
            layout=&profiles->second[pose];
        }
        colors.clear();
        const unsigned paletteStart=layout?layout->palette*16:0;
        const unsigned paletteCount=layout?16:64;
        for(unsigned index = 0; index < paletteCount; ++index)
            colors.push_back(options.palette.at(paletteStart + index));
        for(const auto& part : actorFrame(images, pose).parts) {
            const int left=int(actor.position.x)-options.cameraX+part.x+(layout?layout->x:0);
            const int top=int(actor.position.y)-options.cameraY+part.y+(layout?layout->y:0);
            const auto width=unsigned(part.width),height=unsigned(part.height);
            const bool front=layout?layout->priority:part.priority;
            for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
                const int px=left+int(x),py=top+int(y);
                const unsigned sx=layout&&layout->flipX?width-1-x:x;
                const unsigned sy=layout&&layout->flipY?height-1-y:y;
                const auto alpha=images.rgba(part,sx,sy)>>24;
                if(!viewport.contains(px, py) || !alpha || (priority(px, py) && !front)) continue;
                auto& target = pixels[viewport.offset(px, py)];
                target=blendRgb(target,images.color(part,sx,sy,colors,character?options.characterPaletteShift:0),alpha);
                if(actorDepth) (*actorDepth)[viewport.offset(px, py)] = actor.position.y;
            }
        }
    }
}
}
