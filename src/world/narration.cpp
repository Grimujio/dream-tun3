#include "tt/render/viewport.hpp"
#include "tt/world/narration.hpp"
#include "tt/world/session.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
Narration::Narration(const Content& content) {
    const ResourceBundle resources(content);
    const auto& definitions = resources.json("narration.json");
    if(definitions.at("schema") != 1) throw std::runtime_error("Unsupported narration schema");
    const auto& messages = definitions.at("messages");
    if(!messages.is_object()) throw std::runtime_error("Invalid narration message table");
    for(const auto& entry : messages.items()) {
        unsigned id = 0;
        try {
            size_t consumed = 0;
            const auto value = std::stoul(entry.key(), &consumed);
            if(consumed != entry.key().size() || value > 65535) throw std::out_of_range("narration");
            id = unsigned(value);
        } catch(const std::exception&) { throw std::runtime_error("Invalid narration identity: " + entry.key()); }
        const auto& rows = entry.value().at("program");
        if(!rows.is_array() || rows.empty() || rows.size() > 512) throw std::runtime_error("Invalid narration program");
        std::vector<Command> program;
        program.reserve(rows.size());
        bool terminated = false;
        for(const auto& row : rows) {
            const auto operation = row.at("op").get<std::string>();
            Command command;
            if(operation == "end") {
                command.kind = Command::Kind::End;
                terminated = true;
            } else if(operation == "blank") {
                command.kind = Command::Kind::Blank;
            } else if(operation == "interval") {
                command.kind = Command::Kind::Interval;
                command.frames = uint16_t(json_checks::positive(row.at("frames"), 256));
            } else if(operation == "glyph") {
                command.kind = Command::Kind::Glyph;
                command.glyph = unsigned(json_checks::bounded(row.at("glyph"), 0x10ffff));
                if(!command.glyph || (command.glyph >= 0xd800 && command.glyph <= 0xdfff))
                    throw std::runtime_error("Invalid narration glyph");
            } else {
                throw std::runtime_error("Unknown narration operation");
            }
            program.push_back(command);
        }
        if(!terminated) throw std::runtime_error("Narration program has no terminator");
        if(!programs.emplace(id, std::move(program)).second) throw std::runtime_error("Duplicate narration identity");
    }
}
void WorldSession::beginNarration(unsigned id) {
    narration.begin(id);
    lastMessage = "narration/" + std::to_string(id);
    flow = Flow::Narration;
    storyRuntime.ready = false;
}
void Narration::reset() {
    active = false;
    phase = 0;
    brightness = 0;
    cells = 0;
    visible = 0;
    program = nullptr;
    cursor = 0;
    tick = 0;
    interval = 1;
    fadeInterval = 2;
    fadeStep = 0;
    glyphs.fill(-1);
}
void Narration::begin(unsigned id) {
    reset();
    const auto found = programs.find(id);
    if(found == programs.end()) throw std::runtime_error("Unknown narration identity");
    program = &found->second;
    interval = 1;
    fadeInterval = 2;
    active = true;
    phase = 1;
}
void Narration::step(){
    if(!active)return;
    ++tick;
    if(phase==1||phase==4){
        if(tick % fadeInterval) return;
        ++fadeStep;
        brightness=phase==1?std::min(unsigned(fadeStep),7u):7u-std::min(unsigned(fadeStep),7u);
        if(fadeStep==8){tick=0;fadeStep=0;if(phase==1)phase=2;else{active=false;phase=0;}}
        return;
    }
    if(phase==3){if(tick>=65){phase=4;tick=0;}return;}
    if(tick % interval) return;
    while(program && cursor < program->size()) {
        const auto& command = program->at(cursor++);
        if(command.kind == Command::Kind::End) {
            phase = 3;
            tick = 0;
            return;
        }
        if(command.kind == Command::Kind::Interval) {
            interval = command.frames;
            tick = 0;
            return;
        }
        if(cells>=glyphs.size())throw std::runtime_error("Narration exceeds authored layout");
        if(command.kind == Command::Kind::Blank) {
            ++cells;
            continue;
        }
        glyphs[cells++] = int(command.glyph);
        ++visible;
        tick = 0;
        return;
    }
    throw std::runtime_error("Narration program has no terminator");
}
std::vector<uint32_t> Narration::render(const Content& content) const {
    std::vector<uint32_t> pixels(tt::gameFrame.pixels(), 0);
    unsigned level = (brightness << 5) | (brightness << 2) | (brightness >> 1);
    uint32_t color = level * 0x010101;
    for(unsigned i=0;i<glyphs.size();++i){if(glyphs[i]<0)continue;unsigned glyph=unsigned(glyphs[i]);
        const auto& rows=content.dialogueGlyph(glyph);
        for(unsigned y = 0; y < 16; ++y) {
            unsigned bits = rows[y];
            for(unsigned x = 0; x < 16; ++x)
                if(bits & (0x8000u >> x))
                    pixels[(8 + (i / 16) * 24 + y) * gameFrame.width + 32 + (i % 16) * 16 + x] = color;
        }
    }
    return pixels;
}
Json Narration::snapshot() const {
    if(!active)return {{"active",false}};
    return {{"active",true},{"phase",phase},{"brightness",brightness},{"cells",cells},{"visible",visible},{"glyphs",glyphs}};
}
}
