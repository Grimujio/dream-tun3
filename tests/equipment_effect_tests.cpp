#include "tt/battle/battle.hpp"
#include "tt/characters/character_record.hpp"
#include "tt/inventory/inventory.hpp"
#include "tt/world/session.hpp"
#include "inventory_fixture.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include <iostream>

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void openMenu(tt::WorldSession& world){world.step(tt::InputAction::Menu);}
void menuKey(tt::WorldSession& world,tt::InputAction key){world.step(tt::InputActions{});world.step(key);}
const tt::MenuState& menuState(const tt::WorldSession& world){return world.fieldInteraction().menuState();}
void wideEquipmentAndRestoration(const tt::Content& original) {
    constexpr uint64_t equipmentHp = uint64_t(1) << 40, growth = uint64_t(1) << 42;
    auto items = tt::ResourceBundle(original).json("items.json");
    auto row = [&](unsigned id) -> tt::Json& {
        auto& rows = items.at("items");
        const auto found =
            std::find_if(rows.begin(), rows.end(), [=](const auto& item) { return item.at("id") == id; });
        if(found == rows.end()) throw std::runtime_error("Missing wide equipment fixture definition");
        return *found;
    };
    for(unsigned id : { 242u, 291u }) {
        row(id)["attack"] = UINT32_MAX;
        row(id)["defense"] = 65536;
        row(id)["intelligence"] = INT32_MIN;
        row(id)["speed"] = INT32_MAX;
        row(id)["max_hp"] = equipmentHp;
    }
    row(290)["max_hp"] = UINT64_MAX;
    row(1).at("use")["hp"] = 65536;
    row(1).at("use")["mp"] = 999;
    row(47).at("use")["max_hp"] = growth;
    row(48).at("use")["max_mp"] = UINT64_MAX;
    const auto root = tt::test::sourceFixtureBundle(original.root, "test-output/cap04-wide-items",
                                                    { { "schema", 2 }, { "resources", { { "items.json", items } } } });
    const tt::Content content(root);
    const tt::CombatRules rules(content.combatCatalog());
    tt::Inventory stock(content);
    tt::test::installInventorySlots(stock, { { 0, { 242, 1 } },
                                             { 1, { 291, 1 } },
                                             { 2, { 290, 1 } },
                                             { 3, { 1, 1 } },
                                             { 4, { 47, 1 } },
                                             { 5, { 48, 1 } } });
    tt::PartyRoster party(rules);
    party.recruit(1);
    auto baselineLoadout = party.character(1);
    baselineLoadout.equipment[tt::equipmentSlotIndex(tt::EquipmentSlot::Helmet)] = 0;
    baselineLoadout.equipment[tt::equipmentSlotIndex(tt::EquipmentSlot::Armor)] = 0;
    const auto baseline = rules.equipmentStats(baselineLoadout);
    check(party.changeEquipment(stock, 1, tt::EquipmentSlot::Helmet, stock.referenceAt(0)) &&
              party.changeEquipment(stock, 1, tt::EquipmentSlot::Armor, stock.referenceAt(1)),
          "Wide equipment could not be installed");
    const auto equipped = party.character(1);
    const auto stats = rules.equipmentStats(equipped);
    check(stats.attack == baseline.attack + int64_t(UINT32_MAX) * 2 && stats.defense == baseline.defense + 131072 &&
              stats.intelligence == baseline.intelligence + int64_t(INT32_MIN) * 2 &&
              stats.speed == baseline.speed + int64_t(INT32_MAX) * 2 &&
              stats.maxHp == baseline.maxHp + equipmentHp * 2 && equipped.equipmentHp == stats.maxHp,
          "Equipment aggregation narrowed a flat value or changed its sign");
    const auto before = stock.snapshot();
    check(!party.changeEquipment(stock, 1, tt::EquipmentSlot::Armor, stock.referenceAt(2)) &&
              stock.snapshot() == before && tt::Json(party.character(1)) == tt::Json(equipped),
          "An overflowing equipment loadout was partially installed");
    auto hero = equipped;
    hero.hp = 1;
    hero.maxMp = 2000;
    hero.mp = 1;
    check(stock.use(3, hero) && hero.hp == 65537 && hero.mp == 1000 && rules.battleItem(1)->hp == 65536 &&
              rules.battleItem(1)->mp == 999,
          "A fixed restoration used a narrower amount or interpreted 999 as full");
    hero.maxMp = equipped.maxMp;
    hero.mp = std::min(hero.mp, hero.maxMp);
    check(stock.use(4, hero) && hero.bonusHp == growth, "Permanent growth narrowed its stored bonus");
    const auto beforeTonic = stock.snapshot();
    const tt::Json beforeHero = hero;
    check(!stock.use(5, hero) && stock.snapshot() == beforeTonic && tt::Json(hero) == beforeHero,
          "An overflowing permanent bonus was partially applied");
    party.replaceRecord(1, hero);
    const auto path = root.parent_path() / "cap04-wide-party.json";
    party.saveFile(path);
    tt::PartyRoster restored(rules);
    restored.loadFile(path);
    check(restored.character(1).maxHp == hero.maxHp && restored.character(1).bonusHp == growth &&
              restored.character(1).equipmentHp == stats.maxHp,
          "The new save discarded equipment or a permanent bonus");
    const auto leveled = rules.gainExperience(restored.character(1), restored.character(1).remainingXp).character;
    check(leveled.maxHp == rules.characterDefinition(1).growth.at(leveled.level).maxHp + stats.maxHp + growth,
          "Growth after loading discarded the wide equipment or permanent bonus");
}
void arithmeticBoundaries(const tt::CombatRules& rules){
    auto signedCatalog=std::make_shared<tt::CombatCatalog>(rules.definitions());
    signedCatalog->equipment.at(49).intelligence=-1;
    const tt::CombatRules signedRules(signedCatalog);
    auto character=rules.createCharacter(1);
    character.equipment={};character.equipment[0]=49;
    character.maxHp=65500;character.maxMp=65000;
    character.intelligence=0;
    tt::CombatUnit unit;unit.ally=unit.active=true;
    check(signedRules.equipmentStats(character).intelligence==-1,"Encoded equipment intelligence lost its sign");
    check(signedRules.spellAmounts(1,unit,&character,{unit},{}).perTarget.front()==49,"Signed equipment changed healing potency");
    character.equipment={};character.intelligence=17;
    check(rules.spellAmounts(4,unit,&character,{unit,unit,unit},{}).perTarget.front()==55,"Group healing no longer rounds down");
    unit.hp=65400;
    rules.settle(unit,&character,100,tt::CombatChange::HealHp);
    check(unit.hp==65500,"Healing ignored its maximum");
    unit.hp=65400;
    rules.settle(unit,&character,300,tt::CombatChange::HealHp);
    check(unit.hp==65500,"Healing above 65535 did not clamp cleanly to maximum HP");
    unit.mp=7;
    rules.settle(unit,&character,8,tt::CombatChange::DamageMp);
    check(unit.mp==0,"Mana damage underflow restored mana");
    unit.mp=60000;
    rules.settle(unit,&character,2000,tt::CombatChange::DamageMp);
    check(unit.mp==58000,"Mana subtraction did not use clean 64-bit arithmetic");
    unit.hp=10000;
    character.recoveryCarry=10;
    rules.settle(unit,&character,6553,tt::CombatChange::DamageHp);
    check(character.recoveryQueue==33,"Large damage did not fill recovery queue cleanly without 16-bit rollover");
    tt::AttackScratch attack;attack.hit=true;attack.power=65535;
    tt::CombatRandom random{};
    tt::CombatRandom expectedRandom{};
    const auto expectedDirect =
        std::max<uint64_t>(1, tt::combat_arithmetic::percent(tt::combat_arithmetic::hyperbolicDamage(
                                                                 attack.power, attack.power, character.defense),
                                                             96u + expectedRandom.attack().variation()));
    rules.damage(unit,&character,random.attack(),attack);
    check(attack.damage == expectedDirect, "Direct damage was truncated");
    character.intelligence=1200;
    check(rules.spellAmounts(1,unit,&character,{unit},{}).perTarget.front()==1250,"Healing was truncated");
    tt::CombatUnit spellTarget;
    spellTarget.active = true;
    spellTarget.enemyId = 1;
    const auto& spellDef = rules.skill(30);
    const auto spellTotal = tt::checkedAdd(
        tt::combat_arithmetic::percent(character.intelligence, spellDef.statScalePercent), spellDef.offensivePower);
    const auto spellMDef = rules.enemy(spellTarget.enemyId).magicDefense;
    const auto expectedSpell = tt::combat_arithmetic::hyperbolicDamage(spellTotal, spellTotal, spellMDef);
    check(rules.spellAmounts(30, unit, &character, { spellTarget }, {}).perTarget.front() == expectedSpell,
          "Spell damage was truncated");
    // The MP curve closes to 2.8 per level, so the extended fixture needs level 30000 to hold 70000 MP.
    auto veteran = rules.createCharacter(8, 30000);
    veteran.equipment={};
    tt::CombatUnit veteranUnit;veteranUnit.ally=veteranUnit.active=true;
    veteranUnit.hp=veteran.maxHp-10000;veteranUnit.mp=veteran.maxMp;
    const auto originalHp=veteranUnit.hp;
    tt::CombatUnit defender;defender.active=true;defender.enemyId=1;
    tt::AttackScratch strong;strong.hit=true;strong.power=80000;
    rules.damage(defender,nullptr,random.attack(),strong,0);
    check(strong.damage>UINT16_MAX,"Extended physical damage narrowed before settlement");
    const auto healing=rules.spellAmounts(1,veteranUnit,&veteran,{veteranUnit},{},false).perTarget.front();
    check(healing>UINT16_MAX,"Extended healing narrowed or kept the 999 cap");
    rules.settle(veteranUnit,&veteran,healing,tt::CombatChange::HealHp);
    check(veteranUnit.hp==veteran.maxHp&&veteranUnit.hp>originalHp,"Extended healing could not reach maximum HP");
    rules.settle(veteranUnit,&veteran,70000,tt::CombatChange::DamageMp);
    check(veteranUnit.mp==veteran.maxMp-70000,"Extended mana loss narrowed during settlement");
    check(rules.specialSkills(veteran)==rules.specialSkills(rules.createCharacter(8,99)),"Extended level lost existing special moves");
    auto battle = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { character, 0, false } }, random);
    // Verify high enemy ID band resolves cleanly through the percentage formula without crashing.
    battle.units[4].enemyId=100;
    battle.units[4].hp=20;
    const auto& skills=rules.definitions().skills;
    const auto found = std::find_if(skills.begin(), skills.end(), [](const auto& entry) {
        return entry.second.operation == tt::SkillOperation::Assassinate;
    });
    check(found != skills.end(), "Assassination skill missing");
    const auto skill = found->first;
    const auto assn = rules.resolveSkill(battle, 0, skill, { 4 }, random);
    check(!assn.changes.empty()||!assn.misses.empty(),"Assassination formula produced no outcome");
}
void explicitEquipmentEligibility(const tt::Content& content,const tt::CombatRules& rules){
    tt::Inventory inventory(content);
    std::vector<unsigned> actors;
    for(const auto& entry:rules.characterCatalog().entries())actors.push_back(entry.first);
    if(actors.size()<2)throw std::runtime_error("Equipment fixture needs two characters");
    unsigned oppositeSamples=0;
    for(unsigned field=0;field<6;++field){
        const auto slot = tt::equipmentSlotFromIndex(field);
        unsigned allowed=0,denied=0,opposite=0,oppositeActor=0;
        for(const auto& [item,definition]:inventory.items()){
            if(!allowed && inventory.eligible(actors.front(), slot, item)) allowed = item;
            if(!denied && !inventory.eligible(actors.front(), slot, item) && definition.price) denied = item;
            if(!opposite && inventory.eligible(actors.front(), slot, item))
                for(size_t index = 1; index < actors.size(); ++index)
                    if(!inventory.eligible(actors[index], slot, item)) {
                        opposite = item;
                        oppositeActor = actors[index];
                        break;
                    }
            if(allowed&&denied&&opposite)break;
        }
        if(!allowed||!denied)throw std::runtime_error("Six-slot eligibility fixture is incomplete: field="+std::to_string(field)
            +" allowed="+std::to_string(allowed)+" denied="+std::to_string(denied));
        if(opposite)++oppositeSamples;
        tt::Inventory stock(content);
        tt::test::installInventorySlots(stock,{{0,{uint16_t(allowed),1}},{1,{uint16_t(denied),1}}});
        auto first=rules.createCharacter(actors.front());
        const bool menuAllowed = stock.eligible(first.id, slot, allowed),
                   menuDenied = stock.eligible(first.id, slot, denied);
        unsigned deniedSlot=1;
        if(!stock.changeEquipment(first, slot, stock.referenceAt(0)) || first.equipment.at(field) != allowed)
            throw std::runtime_error("Allowed equipment was rejected");
        for(const auto& entry:stock.entries())if(entry.item==denied)deniedSlot=entry.slot;
        if(stock.changeEquipment(first, slot, stock.referenceAt(deniedSlot)))
            throw std::runtime_error("Denied equipment was accepted");
        if(!menuAllowed||menuDenied)throw std::runtime_error("Menu eligibility disagreed with the domain result");
        if(opposite){
            tt::Inventory otherStock(content);
            tt::test::installInventorySlots(otherStock,{{0,{uint16_t(opposite),1}}});
            auto other=rules.createCharacter(oppositeActor);
            if(otherStock.changeEquipment(other, slot, otherStock.referenceAt(0)))
                throw std::runtime_error("Opposite actor accepted incompatible equipment");
        }
    }
    if(!oppositeSamples)throw std::runtime_error("No actor-specific equipment compatibility sample was found");
    // Verify Ma Chao (7) uses blades and Huang Zhong (6) uses bows.
    check(inventory.eligible(7, tt::EquipmentSlot::Weapon, 113) &&
              !inventory.eligible(7, tt::EquipmentSlot::Weapon, 81),
          "Ma Chao weapon_types must allow blade and reject bow");
    check(inventory.eligible(6, tt::EquipmentSlot::Weapon, 81) &&
              !inventory.eligible(6, tt::EquipmentSlot::Weapon, 113),
          "Huang Zhong weapon_types must allow bow and reject blade");
}
void sharedEquipmentStats(const tt::Content& content,const tt::CombatRules& rules){
    auto character=rules.createCharacter(1);character.equipment={};
    const auto before=rules.equipmentStats(character);
    character.equipment[1]=177;
    const auto after=rules.equipmentStats(character);
    check(after.defense-before.defense==3&&after.attack==before.attack&&after.intelligence==before.intelligence&&after.speed==before.speed,
          "Shared equipment stats did not isolate the authored defense contribution");
    tt::CombatUnit defender;defender.ally=defender.active=true;
    tt::AttackScratch attack;attack.hit=true;attack.power=999;
    tt::CombatRandom random;
    tt::CombatRandom expectedRandom;
    const auto baseDef = uint64_t(character.defense + after.defense);
    const auto expectedBase =
        std::max<uint64_t>(1, tt::combat_arithmetic::percent(tt::combat_arithmetic::hyperbolicDamage(999, 999, baseDef),
                                                             96u + expectedRandom.attack().variation()));
    rules.damage(defender,&character,random.attack(),attack,0);
    check(attack.damage == expectedBase, "Damage did not consume shared base defense");
    attack={};attack.hit=true;attack.power=999;defender.defenseBoost=1;
    const auto boostedDef = tt::combat_arithmetic::boosted(baseDef, 20);
    const auto expectedBoosted = std::max<uint64_t>(
        1, tt::combat_arithmetic::percent(tt::combat_arithmetic::hyperbolicDamage(999, 999, boostedDef),
                                          96u + expectedRandom.attack().variation()));
    rules.damage(defender,&character,random.attack(),attack,0);
    check(attack.damage == expectedBoosted, "Battle defense boost changed the shared base contribution");

    // The armor reaches the bag through a checkpoint fixture, so the session
    // only ever sees a published inventory candidate.
    auto checkpoint=tt::test::stableNewGameCheckpoint(content);
    checkpoint=tt::test::bagFixture(std::move(checkpoint),{{0,177,1}});
    auto world=tt::WorldSession::fromCheckpoint(content,std::move(checkpoint));
    openMenu(*world);
    const auto tap=[&](tt::InputAction button){menuKey(*world,button);};
    tap(tt::InputAction::South);tap(tt::InputAction::South);tap(tt::InputAction::South);tap(tt::InputAction::Confirm);
    tap(tt::InputAction::Confirm);
    if(menuState(*world).page!=tt::MenuPage::Status)
        throw std::runtime_error("Status menu did not open: page="+std::to_string(unsigned(menuState(*world).page))
            +" row="+std::to_string(menuState(*world).rootRow));
    world->render();
    tap(tt::InputAction::Cancel);tap(tt::InputAction::Cancel);tap(tt::InputAction::Cancel);
    openMenu(*world);
    tap(tt::InputAction::South);tap(tt::InputAction::South);tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);tap(tt::InputAction::East);tap(tt::InputAction::Confirm);
    check(menuState(*world).page==tt::MenuPage::Equipment
          &&menuState(*world).stage==tt::MenuStage::List,
          "Equipment preview menu did not open");
    world->render();
}
void baseAccessoryDefinitions(const tt::CombatRules& rules){
    auto character=rules.createCharacter(1);character.equipment={};
    for(const auto& [item,element]:std::vector<std::pair<unsigned,unsigned>>{{338,5},{343,1},{344,3},{345,2},{350,4}}){
        character.equipment[4]=uint16_t(item);
        check(rules.equipmentHalfResistance(character,element)&&!rules.equipmentHalfResistance(character,element%5+1),
              "Base accessory element resistance was not definition-driven");
    }
    character.equipment[4]=347;
    check(rules.equipmentImmune(character,tt::SkillOperation::Assassinate)&&!rules.equipmentImmune(character,tt::SkillOperation::Confusion),
          "Base assassination accessory immunity was incorrect");
    character.equipment[4]=349;
    for(auto operation:{tt::SkillOperation::Blind,tt::SkillOperation::Poison,tt::SkillOperation::Silence,tt::SkillOperation::Confusion,tt::SkillOperation::Sleep})
        check(rules.equipmentImmune(character,operation),"Base common-five immunity was incomplete");
    character.equipment[4]=351;
    check(rules.equipmentImmune(character,tt::SkillOperation::Confusion)&&!rules.equipmentImmune(character,tt::SkillOperation::Sleep),
          "Base confusion immunity leaked to sleep");
    character.equipment[4]=352;
    check(rules.equipmentImmune(character,tt::SkillOperation::Sleep)&&!rules.equipmentImmune(character,tt::SkillOperation::Confusion),
          "Base sleep immunity leaked to confusion");
    character.equipment[4]=337;
    check(!rules.equipmentEffect(character,tt::EquipmentPassive::Physical)&&!rules.equipmentHalfResistance(character,1),
          "Effectless base accessory gained a passive");
}

void weaponClassesAndElementMatchups(const tt::Content& content, const tt::CombatRules& rules) {
    const tt::Inventory stock(content);
    std::set<std::string> weaponTypes;
    for(const auto& entry : stock.items())
        if(const auto* type = entry.second.weaponTypeName()) weaponTypes.insert(type);
    check(weaponTypes == std::set<std::string>{ "blade", "bow", "spear", "sword" },
          "Published weapons do not use exactly the four supported types");

    constexpr std::array<unsigned, 5> skills{ 54, 42, 36, 48, 30 };
    constexpr std::array<unsigned, 5> accessories{ 343, 345, 344, 350, 338 };
    constexpr std::array<std::array<uint64_t, 5>, 5> damage{ {
        { 70, 135, 100, 100, 135 },
        { 135, 70, 100, 100, 100 },
        { 100, 100, 70, 135, 135 },
        { 100, 100, 135, 70, 135 },
        { 135, 100, 135, 135, 70 },
    } };
    auto zeroMDefCatalog = std::make_shared<tt::CombatCatalog>(rules.definitions());
    zeroMDefCatalog->enemy(1).magicDefense = 0;
    const tt::CombatRules zeroMDefRules(zeroMDefCatalog);
    tt::CombatUnit player, enemy;
    player.active = player.ally = enemy.active = true;
    player.hp = 100;
    enemy.enemyId = 1;
    for(size_t attack = 0; attack < skills.size(); ++attack) {
        const auto skill = skills[attack];
        check(zeroMDefRules.skill(skill).element == attack + 1, "A published skill decoded to the wrong element");
        for(size_t defend = 0; defend < skills.size(); ++defend) {
            enemy.type = uint8_t(defend + 1);
            check(zeroMDefRules.spellAmounts(skill, player, nullptr, { enemy }, {}, true, 100, 100).perTarget.at(0) ==
                      damage[attack][defend],
                  "An authored pair in the five-element damage matrix changed");
            auto wearer = zeroMDefRules.createCharacter(1);
            wearer.equipment = {};
            wearer.magicDefense = 0;
            wearer.equipment[tt::equipmentSlotIndex(tt::EquipmentSlot::Accessory1)] = accessories[defend];
            check(zeroMDefRules.spellAmounts(skill, enemy, nullptr, { player }, { wearer }, true, 100, 100)
                          .perTarget.at(0) == (attack == defend ? 50u : 100u),
                  "An elemental accessory resisted the wrong spell or applied its half reduction twice");
        }
    }

    auto varied = std::make_shared<tt::CombatCatalog>(rules.definitions());
    varied->equipment.at(386).rate = 10;
    const tt::CombatRules variedRules(varied);
    const auto equipped = [&](bool reverse) {
        auto character = variedRules.createCharacter(1);
        character.equipment = {};
        character.hp = character.maxHp = 1000;
        tt::Inventory bag(content);
        tt::test::installInventorySlots(bag, { { 0, { 369, 1 } }, { 1, { 386, 1 } }, { 2, { 397, 1 } } });
        const auto equip = [&](tt::EquipmentSlot slot, unsigned entry) {
            check(bag.changeEquipment(character, slot, bag.referenceAt(entry)),
                  "Passive order fixture could not equip");
        };
        if(reverse) {
            equip(tt::EquipmentSlot::Armor, 2);
            equip(tt::EquipmentSlot::Helmet, 1);
            equip(tt::EquipmentSlot::Shield, 0);
        } else {
            equip(tt::EquipmentSlot::Shield, 0);
            equip(tt::EquipmentSlot::Helmet, 1);
            equip(tt::EquipmentSlot::Armor, 2);
        }
        check(variedRules.equipmentEffect(character, tt::EquipmentPassive::Physical) == 10,
              "The lower or combined same-category passive won");
        return variedRules.equipmentDamage(character, character.hp, 1000, false);
    };
    check(equipped(false) == 873 && equipped(true) == 873,
          "Equipment installation order changed independent passive composition");

    const tt::ResourceBundle resources(content);
    const auto fixture = [](const std::string& path, const tt::Json& value) {
        return tt::Json{ { "schema", 2 }, { "resources", { { path, value } } } };
    };
    const auto reject = [](const auto& operation, const char* diagnostic) {
        try {
            operation();
        } catch(const std::exception& error) {
            check(std::string(error.what()).find(diagnostic) != std::string::npos, error.what());
            return;
        }
        throw std::runtime_error("An out-of-contract equipment definition was accepted");
    };
    auto items = resources.json("items.json");
    auto& itemRows = items.at("items");
    const auto sword =
        std::find_if(itemRows.begin(), itemRows.end(), [](const auto& row) { return row.at("id") == 49; });
    check(sword != itemRows.end(), "Missing the authored sword fixture");
    (*sword)["type"] = "axe";
    const auto root =
        tt::test::sourceFixtureBundle(content.root, "test-output/des07-equipment", fixture("items.json", items));
    reject([&] { tt::Content(root).inventoryCatalog(); }, "Unknown item type");
    (*sword)["type"] = "sword";
    (*sword)["passive"] =
        tt::Json::array({ { { "id", "all" }, { "percent", 3 } }, { { "id", "physical" }, { "percent", 5 } } });
    tt::test::updateSourceFixtureResources(root, fixture("items.json", items));
    reject([&] { tt::Content(root).combatCatalog(); }, "cannot use at() with array");
    tt::test::updateSourceFixtureResources(root, fixture("items.json", resources.json("items.json")));
    auto spells = resources.json("skills.json");
    auto& spellRows = spells.at("skills");
    const auto fire =
        std::find_if(spellRows.begin(), spellRows.end(), [](const auto& row) { return row.at("id") == 30; });
    check(fire != spellRows.end(), "Missing the authored elemental skill fixture");
    (*fire)["element"] = "water";
    tt::test::updateSourceFixtureResources(root, fixture("skills.json", spells));
    reject([&] { tt::Content(root).combatCatalog(); }, "Unknown compiled combat definition: water");
}
void magicDefenseResolution(const tt::CombatRules& rules) {
    // 1. Helmets grant magicDefense (no maxHp); armors grant maxHp (no magicDefense).
    const auto& helmet = rules.equipment(241);
    const auto& armor = rules.equipment(289);
    check(helmet.magicDefense == 7 && helmet.maxHp == 0, "Helmet did not map max_hp 1:1 to magic_defense");
    check(armor.maxHp == 18 && armor.magicDefense == 0, "Armor max_hp did not scale by 1.6x");

    auto hero = rules.createCharacter(1, 30);
    hero.equipment = {};
    const uint64_t baseMDef = hero.magicDefense;
    check(rules.totalMagicDefense(hero) == baseMDef, "Unarmed totalMagicDefense did not match base");
    hero.equipment[tt::equipmentSlotIndex(tt::EquipmentSlot::Helmet)] = 241;
    check(rules.equipmentStats(hero).magicDefense == 7 && rules.totalMagicDefense(hero) == baseMDef + 7,
          "Helmet magic_defense did not add to totalMagicDefense");

    // 2. Single-target & group attack spells use unsplit total in magic defense mitigation.
    tt::CombatUnit allyUnit, enemyUnit;
    allyUnit.active = allyUnit.ally = enemyUnit.active = true;
    allyUnit.hp = 1000;
    enemyUnit.enemyId = 138; // Sima Yi Lv.99 (S tier)
    enemyUnit.type = 0;      // Neutral element
    const uint64_t simaYiMDef = rules.enemy(138).magicDefense;
    const uint64_t simaZhaoMDef = rules.enemy(137).magicDefense;
    const uint64_t simaShiMDef = rules.enemy(136).magicDefense;
    check(simaYiMDef > simaZhaoMDef && simaZhaoMDef > simaShiMDef, "Sima family magic_defense ladder violated");
    check(rules.enemy(28).magicDefense == 200000, "Story special magic_defense must be 200000");

    const auto heroInt = tt::combat_arithmetic::adjusted(hero.intelligence, rules.equipmentStats(hero).intelligence);
    const auto singleTotal = tt::checkedAdd(tt::combat_arithmetic::percent(heroInt, rules.skill(30).statScalePercent),
                                            rules.skill(30).offensivePower);
    const auto expectedSingle = tt::combat_arithmetic::hyperbolicDamage(singleTotal, singleTotal, simaYiMDef);
    check(rules.spellAmounts(30, allyUnit, &hero, { enemyUnit }, {}).perTarget.front() == expectedSingle,
          "Single-target spell magic defense mitigation mismatch");

    const auto groupTotal = tt::checkedAdd(tt::combat_arithmetic::percent(heroInt, rules.skill(33).statScalePercent),
                                           rules.skill(33).offensivePower);
    const auto expectedGroup2 =
        tt::combat_arithmetic::hyperbolicDamage(tt::combat_arithmetic::percent(groupTotal, 70), groupTotal, simaYiMDef);
    check(rules.spellAmounts(33, allyUnit, &hero, { enemyUnit, enemyUnit }, {}).perTarget.front() == expectedGroup2,
          "Group spell applied double suppression instead of using unsplit total");

    // 3. Guard gives +20% magicDefense; defenseWeaken lowers magicDefense by -20%; defenseBoost/rear/poison do not
    // affect it.
    auto guardedEnemy = enemyUnit;
    guardedEnemy.guarding = true;
    const auto guardedEnemyMDef = tt::combat_arithmetic::boosted(simaYiMDef, 20);
    const auto expectedGuarded = tt::combat_arithmetic::hyperbolicDamage(singleTotal, singleTotal, guardedEnemyMDef);
    check(rules.spellAmounts(30, allyUnit, &hero, { guardedEnemy }, {}).perTarget.front() == expectedGuarded,
          "Guard did not boost enemy magic_defense by +20%");

    auto weakenedEnemy = enemyUnit;
    weakenedEnemy.defenseWeaken = 3;
    const auto expectedWeakened = tt::combat_arithmetic::hyperbolicDamage(
        singleTotal, singleTotal, tt::combat_arithmetic::reduced(simaYiMDef, 20));
    check(rules.spellAmounts(30, allyUnit, &hero, { weakenedEnemy }, {}).perTarget.front() == expectedWeakened,
          "defenseWeaken did not lower enemy magic_defense by 20%");

    auto statusEnemy = enemyUnit;
    statusEnemy.defenseBoost = 3;
    statusEnemy.rear = true;
    statusEnemy.ailment.apply(tt::CombatStatus::Poison, 3, 1);
    check(rules.spellAmounts(30, allyUnit, &hero, { statusEnemy }, {}).perTarget.front() == expectedSingle,
          "Physical defense boost, rear, or poison leaked into magic_defense");

    // 4. Attack item applies magicDefense; special skill completely ignores magicDefense (until COMBAT-SCALE-03).
    const auto expectedItem = tt::combat_arithmetic::hyperbolicDamage(500, 500, simaYiMDef);
    check(rules.spellAmounts(30, allyUnit, &hero, { enemyUnit }, {}, true, 100, 500).perTarget.front() == expectedItem,
          "Attack item did not apply magic_defense mitigation");

    unsigned specialId = 0;
    for(const auto& [id, def] : rules.definitions().skills) {
        if(def.special && def.operation == tt::SkillOperation::ElementalDamage) {
            specialId = id;
            break;
        }
    }
    check(specialId != 0, "Missing special elemental_damage skill");
    auto storySpecial = enemyUnit;
    storySpecial.enemyId = 28;
    storySpecial.type = 0;
    // Special move targets min(def, mdef) with 50% pierce; against 200,000 story_special defenses it clamps to 1.
    check(rules.spellAmounts(specialId, allyUnit, &hero, { storySpecial }, {}).perTarget.front() == 1,
          "Special skill against story_special did not clamp to 1");

    // 5. Minimum damage floor is 1 against 200,000 magic_defense.
    check(rules.spellAmounts(30, allyUnit, &hero, { storySpecial }, {}).perTarget.front() == 1,
          "Attack spell against story_special did not clamp to minimum damage 1");

    // 6. Enemy casting at ally: Guard +20% magicDefense; defenseWeaken -20%; defenseBoost/rear/poison do not affect it.
    auto guardedAlly = allyUnit;
    guardedAlly.guarding = true;
    const auto enemyTotal = rules.enemy(138).intelligence + rules.skill(30).offensivePower;
    const auto allyMDef = rules.totalMagicDefense(hero);
    const auto expectedAllyPlain = tt::combat_arithmetic::hyperbolicDamage(enemyTotal, enemyTotal, allyMDef);
    const auto expectedAllyGuarded =
        tt::combat_arithmetic::hyperbolicDamage(enemyTotal, enemyTotal, tt::combat_arithmetic::boosted(allyMDef, 20));
    check(rules.spellAmounts(30, enemyUnit, nullptr, { allyUnit }, { hero }).perTarget.front() == expectedAllyPlain,
          "Enemy spell against ally did not apply ally totalMagicDefense");
    check(rules.spellAmounts(30, enemyUnit, nullptr, { guardedAlly }, { hero }).perTarget.front() ==
              expectedAllyGuarded,
          "Guard did not boost ally magic_defense by +20%");
    auto statusAlly = allyUnit;
    statusAlly.defenseBoost = 3;
    statusAlly.rear = true;
    statusAlly.ailment.apply(tt::CombatStatus::Poison, 3, 1);
    check(rules.spellAmounts(30, enemyUnit, nullptr, { statusAlly }, { hero }).perTarget.front() == expectedAllyPlain,
          "Physical defense boost or rear/poison leaked into ally magic_defense");
}
void upgradeTierCatalog(const tt::Content& content, const tt::CombatRules& rules) {
    const tt::Inventory stock(content);
    const auto& equipment = rules.definitions().equipment;
    const auto assets = content.interfaceAssets();
    const auto art = content.battleArtCatalog();
    // 1. 目录派生与 ID 边界：只有武器/盾/头盔/铠甲派生 +1..+10，名称追加阶数，描述与图标继承。
    const std::array<unsigned, 11> percent{ 100, 112, 125, 138, 152, 168, 188, 210, 232, 256, 280 };
    unsigned tieredBases = 0, plainBases = 0;
    for(const auto& [id, definition] : stock.items()) {
        if(tt::equipmentTier(id)) continue;
        check(id < tt::kEquipmentTierStride && tt::equipmentTier(id) == 0 && tt::equipmentBaseId(id) == id &&
                  !tt::isTieredEquipmentId(id),
              "An authored identity was read as a tiered identity");
        const auto slot = definition.upgradeSlot();
        const bool upgradeable = definition.isUpgradeable();
        check(upgradeable == (definition.isWeapon() || definition.type == tt::ItemType::Shield ||
                              definition.type == tt::ItemType::Helmet || definition.type == tt::ItemType::Armor),
              "Only weapons, shields, helmets and armor may carry tiers");
        (upgradeable ? tieredBases : plainBases) += 1;
        const auto baseIt = equipment.find(id);
        check((baseIt != equipment.end()) == definition.isEquipment(),
              "Equipment and item directories disagree on a slot");
        const auto& base = baseIt == equipment.end() ? tt::EquipmentBattleDefinition{} : baseIt->second;
        for(unsigned tier = 1; tier <= tt::kMaxEquipmentTier; ++tier) {
            const auto derived = tt::upgradedEquipmentId(id, tier);
            check(derived == id + tier * 1000 && derived <= 65535 && tt::equipmentTier(derived) == tier &&
                      tt::equipmentBaseId(derived) == id && tt::isTieredEquipmentId(derived),
                  "A derived identity left the uint16_t range or lost its tier");
            const auto* row = stock.itemDefinition(derived);
            if(!upgradeable) {
                check(!row && !equipment.count(derived) && !assets->itemNames.count(derived) &&
                          !assets->itemDescriptions.count(derived) && !assets->itemIcons.count(derived),
                      "A consumable or accessory gained a tiered entry");
                continue;
            }
            check(row && row->type == definition.type && row->shopIcon() == definition.shopIcon() &&
                      equipment.count(derived),
                  "An upgradeable slot is missing a tiered entry");
            auto expectedName = assets->itemNames.at(id);
            tt::appendTierSuffix(expectedName, tier);
            check(expectedName.size() == assets->itemNames.at(id).size() + (tier >= 10 ? 3 : 2) &&
                      expectedName.back() == uint32_t('0' + tier % 10) &&
                      assets->itemNames.at(derived) == expectedName && art->itemNameGlyphs(derived) == expectedName,
                  "A tiered name did not append its +N suffix");
            check(assets->itemDescriptions.at(derived) == assets->itemDescriptions.at(id) &&
                      assets->itemIcons.at(derived) == assets->itemIcons.at(id),
                  "A tiered entry changed the authored description or icon");
            const auto& gear = equipment.at(derived);
            check(gear.speed == base.speed && gear.hitRate == base.hitRate && gear.criticalRate == base.criticalRate &&
                      gear.atbRatePercent == base.atbRatePercent && gear.passive == base.passive &&
                      gear.rate == base.rate,
                  "A tier changed speed, hit, critical, ATB or a passive");
            const auto primary = [&](uint64_t value) {
                const auto scaled = value * percent[tier] / 100;
                const auto floored = value + tier;
                return scaled > floored ? scaled : floored;
            };
            const auto secondary = [&](uint64_t value) { return value * percent[tier] / 100; };
            check(gear.attack == (slot == tt::UpgradeSlot::Weapon ? primary(base.attack) : secondary(base.attack)) &&
                      gear.defense ==
                          (slot == tt::UpgradeSlot::Shield ? primary(base.defense) : secondary(base.defense)) &&
                      gear.magicDefense == (slot == tt::UpgradeSlot::Helmet ? primary(base.magicDefense)
                                                                            : secondary(base.magicDefense)) &&
                      gear.maxHp == (slot == tt::UpgradeSlot::Armor ? primary(base.maxHp) : secondary(base.maxHp)),
                  "A tiered primary or secondary stat left the calibration table");
            check(gear.intelligence == (base.intelligence > 0
                                            ? int32_t(uint64_t(base.intelligence) * percent[tier] / 100)
                                            : base.intelligence),
                  "A tiered intelligence bonus or penalty was mis-scaled");
        }
    }
    check(tieredBases && plainBases, "The tier fixture needs both upgradeable and plain items");
    for(const auto& invalid : std::vector<std::array<unsigned, 3>>{ { 0, 1, 0 }, { 1000, 1, 0 }, { 50, 11, 0 } }) {
        bool rejected = false;
        try {
            tt::upgradedEquipmentId(invalid[0], invalid[1]);
        } catch(const std::exception&) { rejected = true; }
        check(rejected, "An out-of-range base identity or tier was accepted");
    }
    check(tt::isTieredEquipmentId(1001) && tt::isTieredEquipmentId(10410) && !tt::isTieredEquipmentId(50) &&
              !tt::isTieredEquipmentId(11000) && !tt::isTieredEquipmentId(65535),
          "Tiered identity recognition is off at its boundaries");
    check(stock.itemDefinition(50)->attack == 20 && stock.itemDefinition(50)->price == 250 &&
              stock.itemDefinition(50)->sellPrice == std::optional<tt::GoldBalance>(125),
          "The authored +0 row was rewritten by tier derivation");

    // 2. 属性成长校准（按当前 items.json 基础值）。
    const auto tiered = [&](unsigned id, unsigned tier) { return equipment.at(tt::upgradedEquipmentId(id, tier)); };
    check(tiered(50, 10).attack == 56 && tiered(50, 10).intelligence == 8 && tiered(50, 10).criticalRate == 5 &&
              tiered(50, 10).hitRate == 100 && tiered(50, 10).speed == 0 && tiered(50, 10).atbRatePercent == 0,
          "50:青铜剑 +10 attack/intelligence/critical calibration changed");
    check(tiered(137, 10).attack == 868 && tiered(169, 10).attack == 868,
          "The final-chapter attack 310 weapon +10 calibration changed");
    check(tiered(187, 2).defense == 48, "187:影盾 +2 defense calibration changed");
    check(tiered(404, 10).magicDefense == 274 && tiered(404, 10).intelligence == 22 && tiered(404, 10).speed == 8 &&
              tiered(404, 10).passive == tt::EquipmentPassive::Physical && tiered(404, 10).rate == 5,
          "404:金刚神盔 +10 magic defense/intelligence/passive calibration changed");
    check(tiered(407, 10).maxHp == 680 && tiered(407, 10).intelligence == 28 && tiered(407, 10).speed == 10 &&
              tiered(407, 10).passive == tt::EquipmentPassive::All && tiered(407, 10).rate == 3,
          "407:真龙圣甲 +10 HP/intelligence/passive calibration changed");

    // 2b. 路线 B 精确断言：实力分 / 估值 / 面板 / 门槛 / 累计费。
    const auto statsOf = [&](unsigned id) {
        const auto* base = stock.itemDefinition(id);
        return tt::EquipmentUpgradeStats{ base->attack, base->defense, base->magicDefense, equipment.at(id).maxHp,
                                          base->intelligence };
    };
    const auto primaryAt = [&](unsigned id, unsigned tier) {
        const auto& gear = tiered(id, tier);
        return tt::primaryStat(stock.itemDefinition(id)->upgradeSlot(),
                               { gear.attack, gear.defense, gear.magicDefense, gear.maxHp, 0 });
    };
    struct RouteBRow {
        unsigned id;
        uint64_t score, value;
        unsigned tier;
        uint64_t stat;
        unsigned level;
        uint64_t cost;
    };
    for(const auto& row : std::vector<RouteBRow>{ { 49, 3, 121, 3, 15, 3, 120 },
                                                  { 49, 3, 121, 10, 30, 11, 2778 },
                                                  { 50, 6, 294, 3, 27, 4, 293 },
                                                  { 50, 6, 294, 10, 56, 20, 6757 },
                                                  { 177, 3, 114, 10, 13, 11, 2617 },
                                                  { 215, 1, 50, 10, 11, 10, 1146 },
                                                  { 399, 100, 30000, 4, 133, 75, 55500 },
                                                  { 399, 100, 30000, 10, 246, 225, 690000 },
                                                  { 404, 100, 24000, 4, 148, 75, 44400 },
                                                  { 404, 100, 24000, 10, 274, 225, 552000 },
                                                  { 407, 100, 36000, 4, 369, 75, 66600 },
                                                  { 407, 100, 36000, 10, 680, 225, 828000 } }) {
        const auto* base = stock.itemDefinition(row.id);
        const auto slot = base->upgradeSlot();
        const auto stats = statsOf(row.id);
        check(tt::equipmentPowerScore(slot, stats) == row.score &&
                  tt::equipmentReferenceValue(slot, stats) == row.value && primaryAt(row.id, row.tier) == row.stat &&
                  tt::upgradeRequiredLevel(slot, stats, row.tier) == row.level &&
                  tt::cumulativeCost(slot, base->price, stats, row.tier) == row.cost,
              "A Route B calibration row left its formula");
    }

    using tt::upgradeRequiredLevel;
    using tt::UpgradeSlot;
    check(upgradeRequiredLevel(UpgradeSlot::Weapon, { 310 }, 1) == 1 &&
              upgradeRequiredLevel(UpgradeSlot::Weapon, { 310 }, 2) == 25 &&
              upgradeRequiredLevel(UpgradeSlot::Weapon, { 310 }, 3) == 50 &&
              upgradeRequiredLevel(UpgradeSlot::Weapon, { 310 }, 5) == 100 &&
              upgradeRequiredLevel(UpgradeSlot::Weapon, { 310 }, 10) == 225 &&
              upgradeRequiredLevel(UpgradeSlot::Weapon, { 264 }, 10) == 225 &&
              upgradeRequiredLevel(UpgradeSlot::Weapon, { 263 }, 10) == 220 &&
              upgradeRequiredLevel(UpgradeSlot::Weapon, { 41 }, 2) == 4 &&
              upgradeRequiredLevel(UpgradeSlot::Weapon, { 41 }, 10) == 38,
          "The unlock ladder did not run +1 at Lv.1, then 25/50/.../225 scaled down by power score");
    check(upgradeRequiredLevel(UpgradeSlot::Shield, { 0, 74 }, 10) == 220 &&
              upgradeRequiredLevel(UpgradeSlot::Shield, { 0, 75 }, 10) == 225 &&
              upgradeRequiredLevel(UpgradeSlot::Helmet, { 0, 0, 82 }, 10) == 218 &&
              upgradeRequiredLevel(UpgradeSlot::Helmet, { 0, 0, 83 }, 10) == 220 &&
              upgradeRequiredLevel(UpgradeSlot::Helmet, { 0, 0, 84 }, 10) == 225 &&
              upgradeRequiredLevel(UpgradeSlot::Armor, { 0, 0, 0, 206 }, 10) == 220 &&
              upgradeRequiredLevel(UpgradeSlot::Armor, { 0, 0, 0, 207 }, 10) == 225,
          "A defense slot used the wrong base stat or endgame cutoff");

    // 2c. 终局档（score >= 85）全等级无倒挂；同阶下高白值不低于低白值。
    for(const auto slot : { UpgradeSlot::Weapon, UpgradeSlot::Shield, UpgradeSlot::Helmet, UpgradeSlot::Armor }) {
        std::vector<std::pair<uint64_t, tt::EquipmentUpgradeStats>> band;
        for(const auto& [id, definition] : stock.items()) {
            if(tt::equipmentTier(id) || definition.upgradeSlot() != slot) continue;
            const auto stats = statsOf(id);
            if(tt::equipmentPowerScore(slot, stats) >= tt::kEndgamePowerScore)
                band.emplace_back(tt::primaryStat(slot, stats), stats);
        }
        std::sort(band.begin(), band.end(),
                  [](const auto& left, const auto& right) { return left.first < right.first; });
        check(!band.empty(), "The endgame band fixture is empty");
        for(unsigned tier = 0; tier <= tt::kMaxEquipmentTier; ++tier)
            for(size_t index = 1; index < band.size(); ++index)
                check(tt::upgradedPrimary(band[index].first, tier) >= tt::upgradedPrimary(band[index - 1].first, tier),
                      "A higher base stat lost to a lower one at the same tier");
        for(unsigned level = 1; level <= 270; ++level) {
            uint64_t best = 0;
            for(const auto& entry : band) {
                unsigned tier = 0;
                while(tier < tt::kMaxEquipmentTier && level >= upgradeRequiredLevel(slot, entry.second, tier + 1))
                    ++tier;
                const auto value = tt::upgradedPrimary(entry.first, tier);
                check(value >= best, "An endgame item was overtaken by a weaker one at its unlocked tier");
                best = value;
            }
        }
    }

    // 3. 零买价锻造装：401..410 按实力估值定价，与标价无关，派生后仍不可出售。
    const std::array<uint64_t, 10> forgedValue{ 27762, 22548, 22651, 24000, 20068, 19243, 36000, 34642, 33976, 35316 };
    const std::array<unsigned, 11> ratios{ 0, 15, 30, 55, 85, 125, 185, 265, 375, 510, 655 };
    for(unsigned id = 401; id <= 410; ++id) {
        const auto* base = stock.itemDefinition(id);
        check(base && base->price == 0 && !base->sellable(), "The forged fixture row changed its price or sale state");
        const auto slot = base->upgradeSlot();
        const auto stats = statsOf(id);
        check(tt::equipmentReferenceValue(slot, stats) == forgedValue[id - 401],
              "A forged item's reference value left its slot formula");
        for(unsigned tier = 1; tier <= tt::kMaxEquipmentTier; ++tier) {
            check(tt::stepCost(slot, base->price, stats, tier) == forgedValue[id - 401] * ratios[tier] / 100,
                  "A forged item's step cost left the valuation ratio table");
            const auto* row = stock.itemDefinition(tt::upgradedEquipmentId(id, tier));
            check(row && !row->sellable() && !row->sellPrice.has_value() && row->price == forgedValue[id - 401],
                  "A tiered forged item became sellable or lost its reference value");
        }
    }

    // 4. 防套利：卖价增量严格等于累计费用的 20%（总回本 < 100%），传承折抵严格为 70%，溢出不退现。
    for(const auto& [id, definition] : stock.items()) {
        if(tt::equipmentTier(id) || !definition.isUpgradeable() || !definition.sellable()) continue;
        const auto slot = definition.upgradeSlot();
        const tt::EquipmentUpgradeStats stats{ definition.attack, definition.defense, definition.magicDefense,
                                               equipment.at(id).maxHp, definition.intelligence };
        uint64_t cumulative = 0;
        for(unsigned tier = 1; tier <= tt::kMaxEquipmentTier; ++tier) {
            cumulative += tt::stepCost(slot, definition.price, stats, tier);
            const auto* row = stock.itemDefinition(tt::upgradedEquipmentId(id, tier));
            check(row &&
                      row->sellPrice == std::optional<tt::GoldBalance>(*definition.sellPrice + cumulative * 20 / 100) &&
                      *row->sellPrice - *definition.sellPrice == cumulative * 20 / 100 &&
                      *row->sellPrice - *definition.sellPrice < cumulative,
                  "A tiered sell price stopped returning exactly 20% of its cumulative cost");
            const auto credit = cumulative * 70 / 100;
            check(tt::inheritanceCredit(slot, definition.price, stats, tier) == credit && credit < cumulative &&
                      tt::netGold(cumulative, credit) == cumulative - credit && tt::netGold(credit, cumulative) == 0 &&
                      tt::netGold(cumulative, cumulative) == 0,
                  "The 70% inheritance credit or its no-change rule left the integer formula");
        }
    }

    // 5. 卖价只认原基础卖价：242 头巾 +1 的虚拟标价是 P_val 523，卖价仍是 75 + 20% × 78 = 90，
    //    远低于 买 150 + 强化 78，不存在刷钱。
    {
        const auto* headband = stock.itemDefinition(242);
        const auto* headbandOne = stock.itemDefinition(1242);
        const auto stats = statsOf(242);
        check(headband && headbandOne && headband->price == 150 && headband->sellPrice == 75 &&
                  tt::cumulativeCost(headband->upgradeSlot(), headband->price, stats, 1) == 78 &&
                  headbandOne->price == 523 && headbandOne->sellPrice == std::optional<tt::GoldBalance>(90) &&
                  *headbandOne->sellPrice < headband->price + 78,
              "242:头巾 +1 sell price stopped using the authored base sell price");
    }

    // 6. 高标价低白值装点 +1 后卖价不跌：215 镶钻护手 30000 → 30001，303 丝缎服 10000 → 10038。
    {
        const auto* gauntlet = stock.itemDefinition(215);
        const auto* gauntletOne = stock.itemDefinition(1215);
        const auto* silk = stock.itemDefinition(303);
        const auto* silkOne = stock.itemDefinition(1303);
        check(gauntlet && gauntletOne && silk && silkOne && gauntlet->sellPrice == 30000 &&
                  gauntletOne->sellPrice == std::optional<tt::GoldBalance>(30001) && silk->sellPrice == 10000 &&
                  silkOne->sellPrice == std::optional<tt::GoldBalance>(10038),
              "A high-priced low-stat item's +1 sell price fell below its authored sell price");
    }
}
}
int main(int argc,char** argv){try{
    check(argc==2,"Expected current content");tt::Content content(tt::fs::u8path(argv[1]));tt::CombatRules rules(content.combatCatalog());
    arithmeticBoundaries(rules);
    wideEquipmentAndRestoration(content);
    explicitEquipmentEligibility(content,rules);
    sharedEquipmentStats(content,rules);
    baseAccessoryDefinitions(rules);
    weaponClassesAndElementMatchups(content, rules);
    magicDefenseResolution(rules);
    upgradeTierCatalog(content, rules);
    auto character=rules.createCharacter(1);character.equipment={};character.maxHp=1000;character.hp=1000;
    character.equipment[1]=369;
    check(rules.equipmentDamage(character,character.hp,100,false)==95&&rules.equipmentDamage(character,character.hp,1,false)==1,"Physical reduction or minimum damage incorrect");
    character.equipment[2]=386;check(rules.equipmentDamage(character,character.hp,100,false)==95,"Same physical passive stacked");
    character.equipment[3]=397;check(rules.equipmentDamage(character,character.hp,1000,false)==922,"Distinct passive rates did not compose before rounding");
    character.equipment[2]=379;character.hp=300;check(rules.equipmentDamage(character,character.hp,1000,false)==850,"Critical HP boundary/cap incorrect");
    character.hp=301;check(rules.equipmentDamage(character,character.hp,1000,false)==922,"Critical reduction applied above 30% HP");
    character.equipment={};character.equipment[1]=376;character.hp=1000;
    check(rules.equipmentDamage(character,character.hp,100,true)==95&&rules.equipmentDamage(character,character.hp,100,false)==100,"Spell passive affected physical damage");
    character.equipment={};character.equipment[2]=387;
    check(rules.equipmentDamage(character,character.hp,100,true,1)==95&&rules.equipmentDamage(character,character.hp,100,true,0)==100,"Five-element passive affected non-elemental damage");
    const std::vector<std::pair<unsigned,unsigned>> elements{{374,1},{371,2},{373,3},{372,4},{370,5}};
    for(const auto& entry:elements){character.equipment={};character.equipment[1]=uint16_t(entry.first);
        check(rules.equipmentDamage(character,character.hp,100,true,entry.second)==90,"Element-specific passive not applied");
        check(rules.equipmentDamage(character,character.hp,100,true,entry.second%5+1)==100,"Element passive leaked to another element");}
    // Real spell amount kernel: armor and original mount grant a single 50% resistance.
    tt::CombatRandom openingRandom;
    auto setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { character, 0, false } }, openingRandom);
    auto caster=setup.units[4];auto target=setup.units[0];character.equipment={};
    auto zeroHelmetCatalog = std::make_shared<tt::CombatCatalog>(rules.definitions());
    for(const unsigned helmetId : { 380u, 384u, 382u }) zeroHelmetCatalog->equipment.at(helmetId).magicDefense = 0;
    const tt::CombatRules zeroHelmetRules(zeroHelmetCatalog);
    auto spell = [&](const tt::Character& c, unsigned skill) {
        return zeroHelmetRules.spellAmounts(skill, caster, nullptr, { target }, { c }).perTarget.at(0);
    };
    for(const auto& entry:std::vector<std::array<unsigned,4>>{{409,338,35,380},{408,345,47,384},{401,344,41,382}}){
        character.equipment={};const auto baseline=spell(character,entry[2]);
        const unsigned field=entry[0]==401?1:3;character.equipment[field]=uint16_t(entry[0]);
        const auto inherited=spell(character,entry[2]);check(inherited==baseline/2,"Inherited 50% resistance incorrect");
        character.equipment[4]=uint16_t(entry[1]);check(spell(character,entry[2])==inherited,"Mount and armor resistance halved twice");
        character.equipment[2]=uint16_t(entry[3]);check(spell(character,entry[2])==inherited,"Ordinary matching element resistance stacked with 50%");
    }
    // Find a successful original status/KO roll, then replay that exact roll with inherited immunity.
    const std::vector<std::pair<unsigned,std::vector<tt::SkillOperation>>> immunities{
        {381,{tt::SkillOperation::Confusion}},{383,{tt::SkillOperation::Sleep}},{388,{tt::SkillOperation::Assassinate}},
        {400,{tt::SkillOperation::Sleep,tt::SkillOperation::Blind,tt::SkillOperation::Poison,tt::SkillOperation::Confusion,tt::SkillOperation::Silence}},
        {403,{tt::SkillOperation::Sleep,tt::SkillOperation::Blind,tt::SkillOperation::Poison,tt::SkillOperation::Confusion,tt::SkillOperation::Silence}},
        {406,{tt::SkillOperation::Sleep,tt::SkillOperation::Confusion}}};
    for(const auto& item:immunities)for(const auto& operation:item.second){
            unsigned skill = 0;
            for(const auto& entry : rules.definitions().skills)
                if(entry.second.operation == operation) {
                    skill = entry.first;
                    break;
                }
        check(skill!=0,"Missing original status operation");bool verified=false;
        for(unsigned seed=0;seed<256&&!verified;++seed){
            character.equipment={};character.level=1;character.hp=character.maxHp=1000;
            tt::CombatRandom openingRandom;
            auto unprotected =
                rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { character, 0, false } }, openingRandom);
            unprotected.units[4].enemyId = 138;
            auto random = tt::CombatRandom(uint16_t(seed * 257));
            const auto result=rules.resolveSkill(unprotected,4,skill,{0},random);
            const bool applied=operation==tt::SkillOperation::Assassinate?!result.changes.empty():unprotected.units[0].ailment.present();
            if(!applied)continue;
            character.equipment[item.first==400?1:2]=uint16_t(item.first);
            tt::CombatRandom protectedOpening;
            auto protectedState =
                rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { character, 0, false } }, protectedOpening);
            protectedState.units[4].enemyId = 138;
            auto protectedRandom = random;
            const auto blocked = rules.resolveSkill(protectedState, 4, skill, { 0 }, protectedRandom);
            check(blocked.changes.empty()&&blocked.misses.empty()&&!protectedState.units[0].ailment.present(),"Inherited immunity failed or produced an extra notice");
            verified=true;
        }
        check(verified,"Could not establish a successful unprotected comparison roll");
    }
    character.equipment={};character.equipment[1]=400;
    check(!rules.equipmentImmune(character,tt::SkillOperation::Assassinate),"Common-five immunity incorrectly blocked assassination");
    // Production runtime attack -> actual HP loss -> one reflected settlement.
    tt::BattleRuntime battle(content);character=rules.createCharacter(1);character.hp=character.maxHp=999;character.defense=0;
    character.equipment={};character.equipment[3]=410;
    // Assemble the attacker and its initial turn before publishing the battle.
    auto fixture=std::make_shared<tt::CombatCatalog>(rules.definitions());
    fixture->enemy(1).attack = 200;
    battle.rules=tt::CombatRules(std::move(fixture));
    tt::CombatRandom reflectionOpening;
    auto reflection =
        battle.rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { character, 0, false } }, reflectionOpening);
    reflection.units[4].hp=500;
    for(unsigned slot=0;slot<8;++slot)if(slot!=4)reflection.clock.pause(slot);
    reflection.clock.meters[4]=32;
    reflection.clock.rates[4] = tt::CombatClock::fullGauge;
    battle.beginPrepared(std::move(reflection),{});
    while(battle.phase==tt::BattlePhase::Opening)battle.step();
    for(unsigned frame=0;frame<12000&&battle.state.units[4].hp==500;++frame)battle.step();
    const unsigned lost=999-battle.state.units[0].hp;
    check(lost>=20&&500-battle.state.units[4].hp==lost*5/100,"Reflection did not use actual physical HP loss exactly once");
    battle.view.resultLoot({{178,0xfffffffeu},false});const auto first=battle.render();
    battle.view.resultLoot({{178,0xffffffffu},false});
    check(first!=battle.render(),"Large pending loot count truncated its final digit");
    std::cout<<"PASS physical/element/spell/all/critical stacking, 50% inheritance, six immunity variants and runtime reflection\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
