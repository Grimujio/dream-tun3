#pragma once
#include "tt/ui/field_state.hpp"

namespace tt {
class WorldSession;
class FieldInteraction {
public:
    explicit FieldInteraction(WorldSession& session):world(session){}
    void reset();
    void openMenu();
    void openLoadRecords();
    void openRecords(RecordAction action);
    void setRecordPreviews(std::array<RecordPreview,3> previews);
    std::array<uint8_t,8> previewSprites(const RecordPreview& record) const;
    void openShop(unsigned catalog);
    void openTreasure(unsigned argument,bool fromBackup=false,bool collectWorldTreasure=true);
    void step(uint8_t held,uint8_t pressed);
    bool active() const {return request.kind!=WorldInteractionKind::None;}
    const WorldInteraction& current() const {return request;}
    const MenuState& menuState() const {return menu;}
    const ShopState& shopState() const {return shop;}
    const TreasureState& treasureState() const {return treasure;}
    std::optional<RecordRequest> takeRecordRequest();
    void recordFeedback(std::string notice){menu.notice=std::move(notice);}
    Json observe() const;
private:
    friend class InterfaceView;
    friend struct WorldScenarioTestAccess;
    WorldSession& world;
    WorldInteraction request;
    MenuState menu;
    ShopState shop;
    TreasureState treasure;
    uint8_t pressed=0;
    void close();
    void menuStep();
    void shopStep(uint8_t held);
    void craftStep();
    void treasureStep();
    bool awardTreasure(unsigned argument,unsigned recipient=0);
    unsigned treasureSprite(unsigned slot) const;
    CharacterId treasureCharacter(size_t seat) const;
    std::vector<unsigned> shopRows() const;
    unsigned shopItem() const;
    unsigned shopPrice() const;
    unsigned shopCapacity() const;
};
std::vector<CharacterId> fieldRecoveryTargets(const PartySnapshot& party);
}
