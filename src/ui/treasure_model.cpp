#include "tt/world/session.hpp"

namespace tt {
TreasurePresentation WorldSession::treasurePresentation() const {
    TreasurePresentation result;
    result.state=interactions.treasureState();
    result.palette=livePalette;
    result.frame=frame;
    for(unsigned slot=0;slot<unsigned(result.recipientSprites.size());++slot)
        result.recipientSprites[slot]=interactions.treasureSprite(slot);
    return result;
}
}
