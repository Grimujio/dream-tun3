#pragma once
#include "tt/core/content.hpp"
#include <array>
#include <optional>

namespace tt {
enum class ReactionKind {Pulse,Cycle,Drift};
ReactionKind reactionKind(const Json& value);
class SceneReaction {
public:
    bool active() const {return kind.has_value();}
    void begin(ReactionKind effect,std::vector<std::array<int,2>> origins);
    void reset();
    // A completed effect releases its event after its final displayed frame.
    bool step();
    std::vector<std::array<int,3>> commands() const;
    Json snapshot() const;
    void restore(const Json& state);
private:
    std::optional<ReactionKind> kind;
    unsigned phase=0;
    std::vector<std::array<int,2>> origins;
};
}
