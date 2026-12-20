#include "tt/content/battle_art_catalog.hpp"
#include "tt/content/character_resources.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/inventory/equipment_upgrade.hpp"
#include <stdexcept>

namespace tt {
namespace {
unsigned elementSlot(const std::string& name) {
    static const char* const names[] = {"none", "ice", "earth", "thunder", "wind", "fire"};
    for(unsigned i = 0; i < 6; ++i)
        if(name == names[i]) return i;
    return unsigned(-1);
}
BattleClip decodeClip(const Json& source) {
    BattleClip clip;
    if(!source.contains("frames") || !source.at("frames").is_array() || source.at("frames").empty())
        throw std::runtime_error("Battle clip has no frames: " + source.dump(120));
    for(const auto& row : source.at("frames")) {
        if(!row.is_array() || row.size() != 2) throw std::runtime_error("Invalid battle clip frame");
        const auto ticks = row.at(1).get<unsigned>();
        if(ticks < 1 || ticks > 255) throw std::runtime_error("Invalid battle clip frame duration");
        clip.frames.push_back({ row.at(0).get<unsigned>(), ticks });
    }
    if(source.contains("signals"))
        for(const auto& value : source.at("signals")) clip.signals.push_back(value.get<unsigned>());
    if(source.contains("loop")) clip.loop = source.at("loop").get<bool>();
    if(source.contains("clear_on_stop")) clip.clearOnStop = source.at("clear_on_stop").get<bool>();
    if(source.contains("blink_from")) clip.blinkFrom = source.at("blink_from").get<int>();
    return clip;
}
std::vector<uint32_t> decodeWords(const Json& source) {
    std::vector<uint32_t> result;
    result.reserve(source.size());
    for(const auto& value : source) result.push_back(value.get<uint32_t>());
    return result;
}
std::vector<int> decodeInts(const Json& source) {
    std::vector<int> result;
    result.reserve(source.size());
    for(const auto& value : source) result.push_back(value.get<int>());
    return result;
}
std::vector<std::vector<int>> decodeRows(const Json& source) {
    std::vector<std::vector<int>> result;
    result.reserve(source.size());
    for(const auto& row : source) result.push_back(decodeInts(row));
    return result;
}
template<size_t N>
std::array<uint32_t, N> decodeWordArray(const Json& source) {
    if(source.size() != N) throw std::runtime_error("Battle palette has the wrong length");
    std::array<uint32_t, N> result{};
    for(size_t i = 0; i < N; ++i) result[i] = source.at(i).get<uint32_t>();
    return result;
}
std::array<int, 4> decodeRect(const Json& source) {
    if(source.size() != 4) throw std::runtime_error("Battle rectangle has the wrong length");
    std::array<int, 4> result{};
    for(size_t i = 0; i < 4; ++i) result[i] = source.at(i).get<int>();
    return result;
}
BattleGlyph decodeGlyph(const Json& source) {
    if(!source.is_array() || source.size() != 2) throw std::runtime_error("Invalid battle glyph row");
    return {source.at(0).get<uint32_t>(), source.at(1).get<uint32_t>()};
}
std::vector<BattleGlyph> decodeGlyphs(const Json& source) {
    std::vector<BattleGlyph> result;
    result.reserve(source.size());
    for(const auto& row : source) result.push_back(decodeGlyph(row));
    return result;
}
BattleTrajectory decodeTrajectory(const Json& source) {
    BattleTrajectory result;
    for(const auto& row : source.at("steps")) {
        if(!row.is_array() || row.size() != 2) throw std::runtime_error("Invalid battle trajectory step");
        result.steps.push_back({row.at(0).get<int>(), row.at(1).get<int>()});
    }
    result.repeats = source.value("repeats", false);
    result.removes = source.value("removes", false);
    result.blinkFrom = source.value("blink_from", -1);
    return result;
}
unsigned decodeRestoreTiming(const Json& source, const char* key) {
    if(!source.contains(key)) return 3;
    try {
        return unsigned(json_checks::positive(source.at(key), 255));
    } catch(const json_checks::InvalidValue&) {
        throw std::runtime_error(std::string("Invalid battle palette ") + key);
    }
}
BattleEffectFamily decodeFamily(const std::string& name) {
    static const std::map<std::string, BattleEffectFamily> families = {
        {"alternating_volley", BattleEffectFamily::AlternatingVolley},
        {"centered_sigils", BattleEffectFamily::CenteredSigils},
        {"charged_group", BattleEffectFamily::ChargedGroup},
        {"charged_projectile", BattleEffectFamily::ChargedProjectile},
        {"drain_streams", BattleEffectFamily::DrainStreams},
        {"drifting_impact", BattleEffectFamily::DriftingImpact},
        {"escape_smoke", BattleEffectFamily::EscapeSmoke},
        {"falling_impacts", BattleEffectFamily::FallingImpacts},
        {"falling_sparks", BattleEffectFamily::FallingSparks},
        {"frost_pulse", BattleEffectFamily::FrostPulse},
        {"group_healing", BattleEffectFamily::GroupHealing},
        {"healing_motes", BattleEffectFamily::HealingMotes},
        {"hero_dive", BattleEffectFamily::HeroDive},
        {"hero_flare", BattleEffectFamily::HeroFlare},
        {"horizontal_gusts", BattleEffectFamily::HorizontalGusts},
        {"ice_queen", BattleEffectFamily::IceQueen},
        {"ice_veil", BattleEffectFamily::IceVeil},
        {"inspection", BattleEffectFamily::Inspection},
        {"monk_scene", BattleEffectFamily::MonkScene},
        {"poison_mist", BattleEffectFamily::PoisonMist},
        {"revival", BattleEffectFamily::Revival},
        {"rising_flare", BattleEffectFamily::RisingFlare},
        {"rising_shower", BattleEffectFamily::RisingShower},
        {"rock_volley", BattleEffectFamily::RockVolley},
        {"row_storm", BattleEffectFamily::RowStorm},
        {"serpent_scene", BattleEffectFamily::SerpentScene},
        {"seven_orbs", BattleEffectFamily::SevenOrbs},
        {"sky_figure", BattleEffectFamily::SkyFigure},
        {"snow_field", BattleEffectFamily::SnowField},
        {"staggered_impacts", BattleEffectFamily::StaggeredImpacts},
        {"staggered_tempest", BattleEffectFamily::StaggeredTempest},
        {"stat_orbits", BattleEffectFamily::StatOrbits},
        {"summon_portrait", BattleEffectFamily::SummonPortrait},
        {"summon_scene", BattleEffectFamily::SummonScene},
        {"sustained_quake", BattleEffectFamily::SustainedQuake},
        {"sweeping_rider", BattleEffectFamily::SweepingRider},
        {"sword_servant", BattleEffectFamily::SwordServant},
        {"target_burst", BattleEffectFamily::TargetBurst},
        {"wind_field", BattleEffectFamily::WindField},
        {"wind_portrait", BattleEffectFamily::WindPortrait},
        {"cure_sparkles", BattleEffectFamily::CureSparkles},
        {"recovery_orbits", BattleEffectFamily::RecoveryOrbits},
    };
    const auto found = families.find(name);
    if(found == families.end()) throw std::runtime_error("Unknown battle effect family: " + name);
    return found->second;
}
BattleEffectDef decodeEffect(const Json& source) {
    BattleEffectDef effect;
    effect.family = decodeFamily(source.at("family").get<std::string>());
    effect.palette = decodeWordArray<13>(source.at("palette"));
    effect.animation = decodeClip(source.at("animation"));
    if(source.contains("impact_animation")) effect.impactAnimation = decodeClip(source.at("impact_animation"));
    if(source.contains("carrier_animation")) effect.carrierAnimation = decodeClip(source.at("carrier_animation"));
    if(source.contains("aura_animation")) effect.auraAnimation = decodeClip(source.at("aura_animation"));
    if(source.contains("splash_animation")) effect.splashAnimation = decodeClip(source.at("splash_animation"));
    if(source.contains("animations"))
        for(const auto& clip : source.at("animations")) effect.animations.push_back(decodeClip(clip));
    const auto words = [&](const char* key, std::vector<uint32_t>& target) {
        if(source.contains(key)) target = decodeWords(source.at(key));
    };
    const auto ints = [&](const char* key, std::vector<int>& target) {
        if(source.contains(key)) target = decodeInts(source.at(key));
    };
    const auto rows = [&](const char* key, std::vector<std::vector<int>>& target) {
        if(source.contains(key)) target = decodeRows(source.at(key));
    };
    words("black_background", effect.blackBackground);
    words("bright_colors", effect.brightColors);
    words("flash_colors", effect.flashColors);
    words("pink_colors", effect.pinkColors);
    words("pulse_colors", effect.pulseColors);
    words("reveal_colors", effect.revealColors);
    words("white_colors", effect.whiteColors);
    ints("column_wave", effect.columnWave);
    ints("hidden_enemies", effect.hiddenEnemies);
    ints("line_scroll", effect.lineScroll);
    ints("motion_y", effect.motionY);
    ints("orbit_frames", effect.orbitFrames);
    ints("row_deltas", effect.rowDeltas);
    ints("row_pattern", effect.rowPattern);
    if(source.contains("stage_frames"))
        for(const auto& value : source.at("stage_frames")) effect.stageFrames.push_back(value.get<unsigned>());
    rows("placements", effect.placements);
    rows("impacts", effect.impacts);
    rows("motion", effect.motion);
    rows("motion_xy", effect.motionXY);
    rows("panel_fonts", effect.panelFonts);
    rows("debris", effect.debris);
    rows("reset_offsets", effect.resetOffsets);
    rows("slashes", effect.slashes);
    rows("snowflakes", effect.snowflakes);
    rows("targets", effect.targets);
    if(source.contains("trajectories"))
        for(const auto& row : source.at("trajectories")) effect.trajectories.push_back(decodeTrajectory(row));
    if(source.contains("trajectory")) effect.trajectory = decodeTrajectory(source.at("trajectory"));
    ints("elements", effect.elements);
    effect.sound = source.value("sound", 0u);
    effect.startSound = source.value("start_sound", 0u);
    effect.impactSound = source.value("impact_sound", 0u);
    effect.frame = source.value("frame", 0u);
    effect.mode = source.value("mode", 0u);
    effect.copies = source.value("copies", 1u);
    effect.cycles = source.value("cycles", 0u);
    effect.hasRestoreCycles = source.contains("restore_cycles");
    effect.restoreCycles = decodeRestoreTiming(source, "restore_cycles");
    effect.restoreDelay = decodeRestoreTiming(source, "restore_delay");
    if(effect.family == BattleEffectFamily::CenteredSigils && !effect.hasRestoreCycles)
        throw std::runtime_error("Centered sigils require restore_cycles");
    if(source.contains("delayed_sound_limit")) effect.delayedSoundLimit = source.at("delayed_sound_limit").get<int>();
    effect.group = source.value("group", false);
    effect.fixedDepth = source.value("fixed_depth", false);
    effect.relative = source.value("relative", false);
    effect.driftWhenBlink = source.value("drift_when_blink", false);
    return effect;
}
} // namespace

BattleArtCatalog::BattleArtCatalog(const Content& content) {
    const ResourceBundle bundle(content);
    const auto& art = bundle.json("battle_art.json");
    if(art.at("schema") != 6) throw std::runtime_error("Invalid battle art schema");

    const auto& presentation = art.at("presentation");
    overlaySpec.popupPath = decodeInts(presentation.at("popup_y"));
    overlaySpec.popupColors = decodeWordArray<5>(presentation.at("popup_colors"));
    for(const auto& source : presentation.at("status_animations")) {
        BattleClip clip = decodeClip(source);
        if(clip.frames.empty()) throw std::runtime_error("Empty battle status animation");
        if(!overlaySpec.statusClips.emplace(clip.frames.front().frame, std::move(clip)).second)
            throw std::runtime_error("Duplicate battle status animation");
    }
    leapY = decodeInts(presentation.at("party_leap_y"));
    for(const auto& row : presentation.at("target_shake")) {
        if(!row.is_array() || row.size() != 2) throw std::runtime_error("Invalid battle target shake");
        shakePath.push_back({row.at(0).get<int>(), row.at(1).get<int>()});
    }
    sine = presentation.at("orbit_sine").get<std::array<uint16_t, 91>>();
    for(const auto& banner : presentation.at("banners")) {
        BattleBannerSpec spec;
        spec.x = banner.at("x").get<unsigned>();
        spec.y = banner.at("y").get<unsigned>();
        spec.width = banner.at("width").get<unsigned>();
        spec.height = banner.at("height").get<unsigned>();
        for(const auto& value : banner.at("map")) {
            if(!value.is_array() || value.size() != 5) throw std::runtime_error("Invalid battle banner map");
            TileCell cell;
            if(!value.at(0).is_null()) cell.tile = uint16_t(value.at(0).get<unsigned>());
            cell.paletteBank = uint8_t(value.at(1).get<unsigned>());
            cell.flipX = value.at(2).get<bool>();
            cell.flipY = value.at(3).get<bool>();
            cell.foreground = value.at(4).get<bool>();
            spec.cells.push_back(cell);
        }
        bannerSpecs.push_back(std::move(spec));
    }
    const auto& fonts = presentation.at("result_fonts");
    static const char* noticeNames[] = {"victory",   "experience", "gold",           "level",  "learned",
                                        "defeat",    "escape_attempt", "escape_failed", "escaped", "enemy_departure"};
    for(unsigned i = 0; i < 10; ++i) notices.emplace(i, decodeGlyphs(fonts.at(noticeNames[i])));
    levelNames = decodeGlyphs(fonts.at("level_names").at(0));
    for(const auto& code : presentation.at("critical_notices").at("party"))
        criticalParty.push_back(code.get<uint32_t>());
    for(const auto& code : presentation.at("critical_notices").at("enemy"))
        criticalEnemy.push_back(code.get<uint32_t>());
    rewardDigitTiles =
        decodeHexTiles(presentation.at("reward_digits").get<std::string>(), 20 * 64, "battle reward digit sheet");
    partyRow = decodeWordArray<16>(art.at("party_palette"));
    enemyRow = decodeWordArray<10>(art.at("enemy_palette"));
    koColors = decodeWordArray<4>(presentation.at("enemy_ko_colors"));
    uiTilesKey = presentation.at("ui_tiles").get<std::string>();
    digitTilesKey = presentation.at("digit_tiles").get<std::string>();
    effectSpritesKey = art.at("effect_sprites").get<std::string>();
    backgroundSpritesKey = art.at("background_sprites").get<std::string>();
    foregroundSpritesKey = art.at("foreground_sprites").get<std::string>();

    for(const auto& item : art.at("banks").items())
        imageBanks.emplace(item.key(), BattleImageBank{item.value().at("file").get<std::string>(),
                                                       item.value().at("bytes").get<size_t>()});
    for(const auto& item : art.at("summon_forms").items())
        summonForms.emplace(unsigned(std::stoul(item.key())), decodeWordArray<13>(item.value().at("palette")));
    const auto& backgrounds = art.at("backgrounds");
    if(!backgrounds.is_object()) throw std::runtime_error("Expected battle backgrounds by encounter ID");
    for(const auto& item : backgrounds.items()) {
        const auto id = std::stoul(item.key());
        if(id > 65535 || std::to_string(id) != item.key()) throw std::runtime_error("Invalid background ID");
        backgroundArt.emplace(unsigned(id), BattleBackgroundArt{ decodeWordArray<16>(item.value().at("palette")) });
    }
    for(const auto& item : art.at("enemies").items()) {
        BattleEnemyArt entry;
        entry.width = item.value().at("width").get<unsigned>();
        entry.height = item.value().at("height").get<unsigned>();
        entry.sprite = item.value().at("sprite").get<std::string>();
        entry.authored = item.value().value("authored", false);
        entry.paletteOffset = item.value().at("palette_offset").get<unsigned>();
        entry.palette = decodeWords(item.value().at("palette"));
        if(entry.palette.size() + entry.paletteOffset > 16)
            throw std::runtime_error("Enemy palette outside the enemy palette row");
        enemyArt.emplace(unsigned(std::stoul(item.key())), std::move(entry));
    }
    for(const auto& source : art.at("hits")) {
        BattleHitArt hit;
        if(!source.is_null()) {
            hit.x = source.at("x").get<int>();
            hit.y = source.at("y").get<int>();
            hit.animation = decodeClip(source.at("animation"));
            if(source.contains("palette")) hit.palette = decodeWords(source.at("palette"));
        }
        hitArt.push_back(std::move(hit));
    }
    const auto& prelude = art.at("summon_prelude");
    summonArt.dropAnimation = decodeClip(prelude.at("drop_animation"));
    summonArt.moteAnimation = decodeClip(prelude.at("mote_animation"));
    summonArt.exitAnimation = decodeClip(prelude.at("exit_animation"));
    for(const auto& row : prelude.at("placements")) {
        if(!row.is_array() || row.size() != 3) throw std::runtime_error("Invalid summon placement");
        summonArt.placements.push_back({row.at(0).get<int>(), row.at(1).get<int>(), row.at(2).get<int>()});
    }
    for(const auto& item : art.at("skill_effects").items())
        skillEffects.emplace(unsigned(std::stoul(item.key())), decodeEffect(item.value()));
    for(const auto& item : art.at("item_effects").items())
        itemEffects.emplace(unsigned(std::stoul(item.key())), decodeEffect(item.value()));

    const auto& skills = bundle.json("skills.json");
    for(const auto& row : skills.at("skills"))
        skillGlyphs.emplace(row.at("id").get<unsigned>(), decodeWords(row.at("name_glyphs")));
    const auto& items = bundle.json("items.json");
    for(const auto& row : items.at("items")) {
        const unsigned id = row.at("id").get<unsigned>();
        const auto glyphs = decodeWords(row.at("name_glyphs"));
        itemGlyphs.emplace(id, glyphs);
        // Tiered equipment reuses the authored battle name plus its "+N" suffix.
        if(!isUpgradeableType(row.at("type").get_ref<const std::string&>())) continue;
        if(id >= kEquipmentTierStride)
            throw std::runtime_error("Upgradeable equipment identity must stay below the tier stride");
        for(unsigned tier = 1; tier <= kMaxEquipmentTier; ++tier) {
            auto tieredGlyphs = glyphs;
            appendTierSuffix(tieredGlyphs, tier);
            itemGlyphs.emplace(upgradedEquipmentId(id, tier), std::move(tieredGlyphs));
        }
    }
    const auto& economy = bundle.json("economy.json").at("labels");
    labels.received = decodeWords(economy.at("received"));
    labels.pending = decodeWords(economy.at("pending"));

    const auto resources = content.characterResources();
    iconsFile = resources->statusIconsFile();
    std::map<std::string, unsigned> customHits;
    for(const auto& character : resources->characters()) {
        const unsigned characterId = character.at("id");
        const auto& presentationData = resources->presentations().at(character.at("presentation").get<std::string>());
        const auto& battle = presentationData.at("battle");
        BattlePartyArt party;
        party.id = characterId;
        party.library = battle.at("library").get<std::string>();
        party.file = battle.at("file").get<std::string>();
        party.hitKind = battle.at("hit_kind").get<unsigned>();
        party.finishAttackClip = battle.value("finish_attack_clip", false);
        const auto& descriptor = bundle.json(party.file);
        std::set<unsigned> frameIds;
        for(auto it = descriptor.at("frames").begin(); it != descriptor.at("frames").end(); ++it)
            frameIds.insert(unsigned(std::stoul(it.key())));
        const auto validateClip = [&](const BattleClip& clip) {
            if(clip.frames.empty()) throw std::runtime_error("Empty character animation");
            for(const auto& frame : clip.frames)
                if(!frameIds.count(frame.frame) || frame.ticks < 1 || frame.ticks > 255)
                    throw std::runtime_error("Invalid character animation frame/timing");
        };
        for(const auto& item : descriptor.at("clips").items()) {
            if(!item.value().is_object()) continue;
            BattleClip clip = decodeClip(item.value());
            validateClip(clip);
            party.clips.emplace(item.key(), std::move(clip));
        }
        party.attackSound = descriptor.at("clips").at("attack_sound").get<unsigned>();
        if(descriptor.contains("hit")) {
            BattleHitArt hit;
            hit.x = descriptor.at("hit").at("x").get<int>();
            hit.y = descriptor.at("hit").at("y").get<int>();
            hit.animation = decodeClip(descriptor.at("hit").at("animation"));
            validateClip(hit.animation);
            if(descriptor.at("hit").contains("palette")) hit.palette = decodeWords(descriptor.at("hit").at("palette"));
            const auto found = customHits.find(party.library);
            if(found != customHits.end()) {
                party.hitKind = found->second;
            } else {
                party.hitKind = unsigned(hitArt.size());
                hit.library = party.library;
                hitLibraries.emplace(party.hitKind, party.library);
                customHits.emplace(party.library, party.hitKind);
                hitArt.push_back(std::move(hit));
            }
        }
        if(battle.contains("trait_effects") && battle.at("trait_effects").is_object()) {
            for(const auto& item : battle.at("trait_effects").items()) {
                const uint16_t traitId = uint16_t(std::stoul(item.key()));
                const auto& source = item.value();
                BattleTraitArt trait;
                trait.silent = source.value("silent", false);
                if(source.contains("combo_clip")) {
                    trait.comboClip = decodeClip(source.at("combo_clip"));
                    trait.comboClip->loop = false;
                    validateClip(*trait.comboClip);
                    party.clips["combo"] = *trait.comboClip;
                }
                if(source.contains("opening_clip")) {
                    trait.openingClip = decodeClip(source.at("opening_clip"));
                    trait.openingClip->loop = false;
                    validateClip(*trait.openingClip);
                    party.clips["opening"] = *trait.openingClip;
                }
                if(source.contains("retry_clip")) {
                    trait.retryClip = decodeClip(source.at("retry_clip"));
                    trait.retryClip->loop = false;
                    validateClip(*trait.retryClip);
                    party.clips["retry"] = *trait.retryClip;
                }
                if(source.contains("item_cast")) {
                    trait.itemCast = decodeClip(source.at("item_cast"));
                    trait.itemCast->loop = false;
                    trait.itemCast->signals.clear();
                    validateClip(*trait.itemCast);
                    trait.itemCastTintFrames = source.at("item_cast").value("tint_frames", 0u);
                    trait.itemCastTintColor = source.at("item_cast").value("tint_color", 0u);
                    party.clips["item_cast"] = *trait.itemCast;
                }
                if(source.contains("followup_cast")) {
                    trait.followUpCast = decodeClip(source.at("followup_cast"));
                    trait.followUpCast->loop = true;
                    trait.followUpCast->signals.clear();
                    validateClip(*trait.followUpCast);
                    trait.followUpCastTintFrames = source.at("followup_cast").value("tint_frames", 0u);
                    trait.followUpCastTintColor = source.at("followup_cast").value("tint_color", 0u);
                    party.clips["followup_cast"] = *trait.followUpCast;
                }
                if(source.contains("dual_popup")) {
                    const auto& dual = source.at("dual_popup");
                    trait.dualPopup = BattleTraitArt::DualPopup{dual.at("delay_frames").get<unsigned>(),
                                                                dual.at("offset_x").get<int>(),
                                                                dual.at("offset_y").get<int>()};
                }
                if(source.contains("dash")) {
                    const auto& dash = source.at("dash");
                    BattleTraitArt::Dash value;
                    value.frames = dash.at("frames").get<unsigned>();
                    value.stepX = dash.at("step_x").get<int>();
                    const auto& afterimage = dash.at("afterimage");
                    value.layers = afterimage.at("layers").get<unsigned>();
                    value.lagFrames = afterimage.at("lag_frames").get<unsigned>();
                    for(const auto& alpha : afterimage.at("alphas"))
                        value.alphas.push_back(uint8_t(alpha.get<unsigned>()));
                    value.fadeFrames = afterimage.at("fade_frames").get<unsigned>();
                    const auto& tint = afterimage.at("tint_rgb");
                    for(unsigned i = 0; i < 3; ++i) value.tintRgb[i] = uint8_t(tint.at(i).get<unsigned>());
                    trait.dash = std::move(value);
                }
                if(source.contains("guard_leap")) {
                    const auto& leap = source.at("guard_leap");
                    BattleTraitArt::GuardLeap value;
                    for(unsigned i = 0; i < 3; ++i) value.durationsByDistance[i] = leap.at("durations_by_distance").at(i);
                    value.windupFrame = leap.at("windup_frame").get<unsigned>();
                    value.guardFrame = leap.at("guard_frame").get<unsigned>();
                    for(const auto& frame : leap.at("approach_frames")) value.approachFrames.push_back(frame);
                    for(const auto& frame : leap.at("retreat_frames")) value.retreatFrames.push_back(frame);
                    for(const auto& row : leap.at("counter_frames"))
                        value.counterFrames.push_back({row.at(0).get<unsigned>(), row.at(1).get<unsigned>()});
                    trait.guardLeap = std::move(value);
                }
                if(source.contains("charge_ring")) {
                    const auto& ring = source.at("charge_ring");
                    trait.chargeRing = BattleTraitArt::ChargeRing{ring.at("pause_frames").get<unsigned>(),
                                                                  ring.at("color").get<uint32_t>(),
                                                                  ring.at("radius_start").get<int>(),
                                                                  ring.at("radius_end").get<int>()};
                }
                if(source.contains("hitstop_frames")) {
                    trait.hasHitstopFrames = true;
                    trait.hitstopFrames = source.at("hitstop_frames").get<unsigned>();
                }
                if(source.contains("spark_burst")) {
                    const auto& spark = source.at("spark_burst");
                    BattleTraitArt::SparkBurst value;
                    value.delayFrames = spark.at("delay_frames").get<unsigned>();
                    value.durationFrames = spark.at("duration_frames").get<unsigned>();
                    value.normalPalette = decodeWords(spark.at("normal_palette"));
                    value.killPalette = decodeWords(spark.at("kill_palette"));
                    trait.sparkBurst = std::move(value);
                }
                if(source.contains("overlay_burst")) {
                    const auto& burst = source.at("overlay_burst");
                    BattleTraitArt::OverlayBurst value;
                    value.kind = burst.at("kind").get<std::string>();
                    value.palette = decodeWords(burst.at("palette"));
                    value.delayFrames = burst.value("delay_frames", 0u);
                    value.durationFrames = burst.at("duration_frames").get<unsigned>();
                    if(burst.contains("frames"))
                        for(const auto& frame : burst.at("frames")) value.frames.push_back(frame.get<unsigned>());
                    trait.overlayBurst = std::move(value);
                }
                if(source.contains("target_flash")) {
                    const auto& flash = source.at("target_flash");
                    trait.targetFlash = BattleTraitArt::TargetFlash{flash.at("frames").get<unsigned>(),
                                                                    flash.at("color").get<uint32_t>(),
                                                                    flash.at("alpha").get<unsigned>()};
                }
                if(source.contains("kill_shake")) {
                    const auto& shake = source.at("kill_shake");
                    trait.killShake = BattleTraitArt::Shake{shake.at("amplitude").get<unsigned>(),
                                                            shake.at("frames").get<unsigned>()};
                }
                if(source.contains("screen_shake")) {
                    const auto& shake = source.at("screen_shake");
                    trait.screenShake = BattleTraitArt::Shake{shake.at("amplitude").get<unsigned>(),
                                                              shake.at("frames").get<unsigned>()};
                }
                if(source.contains("kill_flash_frames")) {
                    trait.hasKillFlashFrames = true;
                    trait.killFlashFrames = source.at("kill_flash_frames").get<unsigned>();
                }
                if(source.contains("weapon_recolor")) {
                    const auto& recolor = source.at("weapon_recolor");
                    BattleTraitArt::WeaponRecolor value;
                    value.cropRect = decodeRect(recolor.at("crop_rect"));
                    if(recolor.contains("frame_rects"))
                        for(const auto& frame : recolor.at("frame_rects").items())
                            value.frameRects.emplace(frame.key(), decodeRect(frame.value()));
                    if(recolor.contains("element_palettes"))
                        for(const auto& element : recolor.at("element_palettes").items()) {
                            const unsigned index = elementSlot(element.key());
                            if(index == unsigned(-1)) continue;
                            value.elementPresent[index] = true;
                            value.elementPalettes[index] = decodeWords(element.value());
                        }
                    if(recolor.contains("tier_palettes"))
                        for(const auto& tier : recolor.at("tier_palettes").items()) {
                            const unsigned index = unsigned(std::stoul(tier.key()));
                            if(index < 1 || index > 3) continue;
                            value.tierPresent[index] = true;
                            value.tierPalettes[index] = decodeWords(tier.value());
                        }
                    trait.weaponRecolor = std::move(value);
                }
                party.traits.emplace(traitId, std::move(trait));
            }
        }
        const auto& ui = presentationData.at("ui");
        const auto& nameGlyphs = ui.at("name_glyphs");
        if(nameGlyphs.size() != 2) throw std::runtime_error("Character level name requires two glyphs");
        if(levelNames.size() < 3) throw std::runtime_error("Invalid battle level name layout");
        party.levelName = levelNames;
        party.levelName[1].code = nameGlyphs.at(0).get<uint32_t>();
        party.levelName[2].code = nameGlyphs.at(1).get<uint32_t>();
        if(descriptor.contains("effect_frames")) {
            if(descriptor.at("effect_frames").contains("inspection"))
                for(const auto& frame : descriptor.at("effect_frames").at("inspection"))
                    party.inspectionFrames.push_back(frame.get<unsigned>());
            if(descriptor.at("effect_frames").contains("dive"))
                for(const auto& frame : descriptor.at("effect_frames").at("dive"))
                    party.diveFrames.push_back(frame.get<unsigned>());
        }
        partyArt.emplace(characterId, std::move(party));
    }
}

const BattleImageBank& BattleArtCatalog::imageBank(const std::string& key) const {
    const auto found = imageBanks.find(key);
    if(found == imageBanks.end()) throw std::runtime_error("Unknown battle image bank " + key);
    return found->second;
}
const BattlePartyArt* BattleArtCatalog::party(unsigned characterId) const {
    const auto found = partyArt.find(characterId);
    return found == partyArt.end() ? nullptr : &found->second;
}
const BattleEnemyArt* BattleArtCatalog::enemy(unsigned enemyId) const {
    const auto found = enemyArt.find(enemyId);
    return found == enemyArt.end() ? nullptr : &found->second;
}
const BattleTraitArt* BattleArtCatalog::trait(unsigned characterId, uint16_t traitId) const {
    const auto* character = party(characterId);
    if(!character) return nullptr;
    const auto found = character->traits.find(traitId);
    return found == character->traits.end() ? nullptr : &found->second;
}
const std::array<uint32_t, 13>* BattleArtCatalog::summonForm(unsigned skill) const {
    const auto found = summonForms.find(skill);
    return found == summonForms.end() ? nullptr : &found->second;
}
const BattleEffectDef* BattleArtCatalog::skillEffect(unsigned skill) const {
    const auto found = skillEffects.find(skill);
    return found == skillEffects.end() ? nullptr : &found->second;
}
const BattleEffectDef* BattleArtCatalog::itemEffect(unsigned item) const {
    const auto found = itemEffects.find(item);
    return found == itemEffects.end() ? nullptr : &found->second;
}
const std::vector<uint32_t>& BattleArtCatalog::skillNameGlyphs(unsigned skill) const {
    const auto found = skillGlyphs.find(skill);
    if(found == skillGlyphs.end()) throw std::runtime_error("Unknown battle skill glyph row");
    return found->second;
}
const std::vector<uint32_t>& BattleArtCatalog::itemNameGlyphs(unsigned item) const {
    const auto found = itemGlyphs.find(item);
    if(found == itemGlyphs.end()) throw std::runtime_error("Unknown battle item glyph row");
    return found->second;
}
const std::vector<BattleGlyph>& BattleArtCatalog::resultNotice(unsigned notice) const {
    static const std::vector<BattleGlyph> empty;
    const auto found = notices.find(notice);
    return found == notices.end() ? empty : found->second;
}
} // namespace tt
