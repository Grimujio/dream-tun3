#pragma once
#include "tt/ui/field_state.hpp"
#include "tt/core/input.hpp"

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
    void openShop(const std::string& shelfId);
    const std::vector<unsigned>& merchantShelf() const;
    void openTreasure(const Reward& reward,bool fromBackup=false,bool collectWorldTreasure=true);
    void step(const InputFrame& input);
    bool active() const {return request.kind!=WorldInteractionKind::None;}
    const WorldInteraction& current() const {return request;}
    const MenuState& menuState() const {return menu;}
    unsigned equipmentCandidateCount(unsigned field) const;
    unsigned equipmentCandidateItem(unsigned field,unsigned row) const;
    const ShopState& shopState() const {return shop;}
    unsigned shopPrice() const;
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
    const std::vector<unsigned>* shelf=nullptr;
    TreasureState treasure;
    void close();
    void menuStep(InputActions pressed);
    void shopStep(const InputFrame& input);
    void craftStep(InputActions pressed);
    void treasureStep(InputActions pressed);
    unsigned treasureSprite(unsigned slot) const;
    CharacterId treasureCharacter(size_t seat) const;
    std::vector<unsigned> shopRows() const;
    unsigned shopItem() const;
    unsigned shopCapacity() const;
};
}
