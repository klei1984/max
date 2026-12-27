/* Copyright (c) 2022 M.A.X. Port Team
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#ifndef TASKATTACK_HPP
#define TASKATTACK_HPP

#include <vector>

#include "spottedunit.hpp"
#include "taskkillunit.hpp"
#include "tasksupportattack.hpp"
#include "turnreach.hpp"

enum {
    ATTACK_STATE_INIT = 0x0,
    ATTACK_STATE_WAIT = 0x1,
    ATTACK_STATE_GATHER_FORCES = 0x2,
    ATTACK_STATE_ADVANCE = 0x3,
    ATTACK_STATE_ADVANCE_USING_TRANSPORT = 0x4,
    ATTACK_STATE_NORMAL_SEARCH = 0x5,
    ATTACK_STATE_BOLD_SEARCH = 0x6,
    ATTACK_STATE_ATTACK = 0x7,
};

class TaskAttack : public Task {
    uint16_t target_team;
    uint8_t op_state;
    SmartList<TaskKillUnit> primary_targets;
    SmartList<TaskKillUnit> secondary_targets;
    SmartPointer<TaskKillUnit> kill_unit_task;
    SmartPointer<TaskSupportAttack> support_attack_task;
    SmartPointer<UnitInfo> leader;
    SmartPointer<Task> leader_task;
    uint32_t access_flags;
    // the domains chosen for the attack, which the air units leave in a turn when they would die near the target
    uint32_t unit_domains{MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT};
    // the turn in which the attack last waited for units or destroyed a target
    int32_t march_turn{0};
    // the last turn in which the attack had no unit or destroyed a target
    int32_t success_turn{0};
    // the last turn in which the attack chose anew among its targets that move
    int32_t choice_turn{-1};
    SmartPointer<UnitInfo> recon_unit;
    SmartObjectArray<ResourceID> managed_unit_types;
    bool attack_zone_reached;
    bool is_sweep{false};
    // the defenders' fire on the current target, summed once per turn and target
    const SpottedUnit* fire_target{nullptr};
    int32_t fire_turn{-1};
    int32_t defenders_fire{0};
    SmartList<UnitInfo> fodder_units;
    int32_t fodder_turn{-1};
    int32_t fodder_cost{0};

    enum : uint8_t {
        STRIKE_ORDER_WAITS,
        STRIKE_ORDER_MOVES,
        STRIKE_ORDER_IN_PLACE,
    };

    /* What a member does in the strike of the group, and how far it is. The first ones draw the reaction fire and go
     * ahead of the others.
     */
    struct StrikeOrder {
        SmartPointer<UnitInfo> unit;
        SmartPointer<Task> task;
        SmartPointer<SpottedUnit> target;
        Point site;
        bool is_first;
        uint8_t state;
    };

    /* The turns in a row that a member has been with the attack at its target without a part in a strike.
     */
    struct MemberWait {
        SmartPointer<UnitInfo> unit;
        int32_t turns;
    };

    std::vector<StrikeOrder> strike_orders;
    std::vector<MemberWait> member_waits;
    int32_t strike_turn{-1};
    // how often the attack looked for a strike in the turn, and how many members were ready at the last time
    int32_t plan_turn{-1};
    int32_t plan_count{0};
    int32_t planned_members{0};

    /* An attack looks for a strike at most this often in a turn.
     */
    static constexpr int32_t PlanLimit{6};

    /* A member that has waited this many turns in a row for a part in a strike decides alone.
     */
    static constexpr int32_t WaitLimit{2};

    enum : uint8_t {
        STRIKE_NONE,
        STRIKE_MOVE,
        STRIKE_HOLD,
    };

    /* The losses within this many cells of a target count for the attack's unit domains.
     */
    static constexpr int32_t KillZoneRange{10};

    /* Two attacks merge only while their current targets lie within this many cells.
     */
    static constexpr int32_t MergeRange{8};

    /* An attack takes on further targets within this many cells of one that is gone.
     */
    static constexpr int32_t NextTargetRange{15};

    /* An attack under way holds its units this many turns after it set out or last destroyed a target.
     */
    static constexpr int32_t MarchTurns{10};

    /* An attack that has units and destroys nothing for this many turns gives up.
     */
    static constexpr int32_t GiveUpTurns{15};

    bool IsHopeless();
    void GiveUp();
    int32_t CountUnits() const;
    bool IsInReach(const SpottedUnit& target) const;
    int32_t GetKillZoneLoss(const SpottedUnit* target, uint32_t domains);
    bool IsInSeaKillZone(const SpottedUnit* target);
    uint32_t EvaluateUnitDomains();
    void AvoidAirKillZone();
    void Finish();
    bool RequestReconUnit(ResourceID unit_type, int32_t safe_distance);
    bool FindReconUnit(ResourceID unit_type, int32_t safe_distance);
    bool IsReconUnitUsable(UnitInfo* unit);
    bool IsWithinAttackRange(SpottedUnit* target, Point position);
    int32_t GetRequiredDamage();
    int32_t GetNeededSight(int32_t safe_distance_air, int32_t safe_distance_ground);
    void GetSafeDistances(int32_t* safe_distance_air, int32_t* safe_distance_ground);
    void UpdateReconUnit();
    void ChooseFirstTarget();
    void CopyTargets(TaskAttack* other);
    bool IsTargetGroupInSight();
    bool IsThereTimeToPrepare();
    bool MoveUnit(Task* task, UnitInfo* unit, Point site, int32_t caution_level);
    Point FindClosestDirectRoute(UnitInfo* unit, int32_t caution_level);
    bool MoveReconUnit(int32_t caution_level);
    bool IsAttackUnderControl();
    bool PlanMoveForReconUnit();
    bool IsViableLeader(UnitInfo* unit);
    Point GetLeaderDestination();
    void FindNewSiteForUnit(UnitInfo* unit);
    bool MoveUnits();
    bool IsAnyTargetInRange();
    bool SeesItsTarget();
    void EvaluateAttackReadiness();
    bool IsDefenderDangerous(SpottedUnit* spotted_unit);
    bool IsNear(const TaskAttack& other) const;
    void RemoveTask(TaskKillUnit* task);
    void AssessEnemyUnits();
    TaskKillUnit* FindNearestTarget() const;
    bool IsSwept(const SpottedUnit& target) const;
    TaskKillUnit* FindNextTarget(UnitInfo& unit, const SpottedUnit& lost_target);
    void PassOnUnits(const std::vector<UnitInfo*>& units, const SpottedUnit& lost_target);
    bool AddNextTarget(const SpottedUnit& lost_target);
    void HandOverUnit(UnitInfo& unit, TaskKillUnit& task);
    void AddTargetsWithinReach(SmartList<UnitInfo>& units);
    uint8_t Strike(Task* task, UnitInfo* unit, Point site);
    bool SendFodder(UnitInfo* unit, Point site, int32_t shots, int32_t site_damage, CostMaps& cost_maps);
    bool IsFodderMoving();
    int32_t GetStrikeDamage();
    void BeginStrikeTurn();
    void CountWaits();
    int32_t GetWait(const UnitInfo& unit) const;
    void RestartWait(UnitInfo& unit);
    int32_t CountReadyMembers();
    bool PlanStrike();
    StrikeOrder* FindStrikeOrder(const UnitInfo& unit);
    bool IsStrikeMoving(const StrikeOrder& order) const;
    bool IsOrderOpen(const StrikeOrder& order) const;
    bool IsStrikeRunning() const;
    bool IsFirstWaveUnderway() const;
    void StartWave(bool is_first);
    void ContinueStrike();
    void FireInPlace(const UnitInfo& unit);
    TaskKillUnit* GetKillTask(SpottedUnit& target);
    void KeepStrikers(TaskKillUnit& task);

    static void FodderMoveFinishedCallback(Task* task, UnitInfo* unit, char result);
    static void StrikeMoveFinishedCallback(Task* task, UnitInfo* unit, char result);

public:
    TaskAttack(SpottedUnit* spotted_unit, uint16_t task_priority);
    ~TaskAttack();

    /* Whether an attack may take a unit of the type along as its spotter.
     */
    static bool IsReconUnitType(ResourceID unit_type);

    /* Keeps the units of a kill task whose target was destroyed for the targets they can strike this turn.
     */
    void PressOn(TaskKillUnit& task);

    /* Keeps the units of a kill task whose target was destroyed for the attack's other targets, or for further ones
     * near the destroyed one when no other needs them.
     */
    void KeepUnits(TaskKillUnit& task);

    /* Whether one of the attack's kill tasks has a unit.
     */
    bool HasUnits() const;

    /* A sweep destroys the remains of a weak team, that of its current target: every unit of the team is a target for
     * it, wherever it goes.
     */
    void SetSweep(bool value);
    bool IsSweep() const;
    bool IsSweepOf(uint16_t team) const;

    /* Adds the kill tasks that have a target to the list.
     */
    void GetKillTasks(std::vector<SmartPointer<TaskKillUnit>>& tasks) const;

    /* Whether the member has had no part in a strike of the group for some turns, so that it decides alone.
     */
    bool DecidesAlone(const UnitInfo& unit) const;

    /* Whether the member still has its part of this turn's strike before it.
     */
    bool IsInStrike(const UnitInfo& unit);

    /* The same for any unit, also while it waits for a path or for an animation to end.
     */
    static bool IsStriking(UnitInfo* unit);

    /* Looks for a strike of the group when more members are ready than before, and gives the unit of the kill task its
     * orders from it. False when the unit has none, has_orders is only set otherwise.
     */
    bool ExecuteStrike(TaskKillUnit& task, UnitInfo& unit, bool* has_orders);

    /* The target of the unit in the strike of this turn once it stands on its site, nullptr without one that is still
     * in sight.
     */
    static SpottedUnit* FindStrikeTarget(UnitInfo* unit);

    /* Whether the unit waits for its wave of a strike or is on the way to its site, so that it saves its shots until it
     * stands there.
     */
    static bool HoldsFire(UnitInfo* unit);

    bool IsUnitTransferable(UnitInfo& unit);
    bool IsUnitLendable(UnitInfo& unit);
    bool IsUnitUsable(UnitInfo& unit);
    bool RefusesUnits(uint16_t task_priority) const;
    int32_t GetCautionLevel(UnitInfo& unit);
    uint16_t GetPriority() const;
    std::string WriteStatusLog() const;
    Rect* GetBounds(Rect* bounds);
    uint8_t GetType() const;
    bool IsNeeded();
    bool IsUrgent();
    void AddUnit(UnitInfo& unit);
    void Init();
    void BeginTurn();
    void ChildComplete(Task* task);
    void EndTurn();
    bool ExchangeOperator(UnitInfo& unit);
    bool Execute(UnitInfo& unit);
    void RemoveSelf();
    void RemoveUnit(UnitInfo& unit);
    void EventTargetLost(SpottedUnit& target);

    UnitInfo* DetermineLeader();
    bool MoveCombatUnit(Task* task, UnitInfo* unit);
    int32_t GetHighestScan();
    bool IsDestinationReached(UnitInfo* unit);
    uint32_t GetAccessFlags() const;
    bool IsExecutionPhase();

    /* Adds the units in the attack's kill tasks and their escorts to the list.
     */
    void GetMembers(std::vector<UnitInfo*>& members);

    /* Sums the strength of the members.
     */
    int32_t GetUnitValue();

    /* Sums the attack times rounds of the armed enemies that cover the current target.
     */
    int32_t GetDefendersFire();

    bool IsCurrentTarget(const TaskKillUnit* task) const;
    TaskKillUnit* GetCurrentTask() const;

#if !defined(NDEBUG)
    std::string GetCensus();
#endif /* !defined(NDEBUG) */
};

#endif /* TASKATTACK_HPP */
