#pragma once

namespace tt {
struct CombatSetup;
enum class BattleMotion {
    Leap,
    EnemyStrike,
    CastApproach,
    EnemyCast,
    Retreat,
    EnemyDeparture,
    EscapeRecoil,
    SwitchOut,
    SwitchIn
};
enum class BattleMotionProgress {Moving,Complete};
enum class BattleCue {AttackSound,AttackContact,AttackClipComplete,RecoilComplete,SkillImpact,EffectsComplete};
enum class BattleFeedback {Pending,Reached,FollowThrough,Interrupted};

class BattlePresentationDriver {
public:
    virtual ~BattlePresentationDriver()=default;
    virtual BattleMotionProgress advanceMotion(BattleMotion motion,const CombatSetup& setup,unsigned actor)=0;
    virtual BattleFeedback feedback(BattleCue cue,const CombatSetup& setup,unsigned actor) const=0;
};
}
