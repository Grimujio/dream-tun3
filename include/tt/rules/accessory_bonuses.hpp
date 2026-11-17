#pragma once
namespace tt {
struct OriginalCharacter;
struct AccessoryBonuses {
    unsigned attack=0,defense=0,intelligence=0,speed=0,periodReduction=0;
};
// Each equipped copy contributes once; immunities and resistance use their own rules.
AccessoryBonuses accessoryBonuses(const OriginalCharacter& character);
}
