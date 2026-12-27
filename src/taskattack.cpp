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

#include "taskattack.hpp"

#include <algorithm>
#include <format>
#include <vector>

#include "access.hpp"
#include "accessmap.hpp"
#include "ai.hpp"
#include "aiattack.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "attack_census.hpp"
#include "continent.hpp"
#include "game_manager.hpp"
#include "randomizer.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "strikeplanner.hpp"
#include "task_manager.hpp"
#include "taskrepair.hpp"
#include "tasktransport.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "world.hpp"

TaskAttack::TaskAttack(SpottedUnit* spotted_unit, uint16_t task_priority)
    : Task(spotted_unit->GetTeam(), nullptr, task_priority) {
    op_state = ATTACK_STATE_INIT;
    attack_zone_reached = false;
    target_team = spotted_unit->GetUnitTeam();
    access_flags = 0;
    march_turn = GameManager_TurnCounter;
    success_turn = GameManager_TurnCounter;

    TaskKillUnit* task = new (std::nothrow) TaskKillUnit(this, spotted_unit, task_priority);

    primary_targets.PushBack(*task);
    secondary_targets.PushBack(*task);
}

TaskAttack::~TaskAttack() {}

static bool TaskAttack_IsMobile(const TaskKillUnit& task) {
    return task.GetSpottedUnit() && !(task.GetSpottedUnit()->GetUnitFlags() & STATIONARY);
}

/* A member of a running strike stays until its part is done.
 */
bool TaskAttack::IsUnitTransferable(UnitInfo& unit) { return !IsInStrike(unit) && Task::IsUnitTransferable(unit); }

bool TaskAttack::IsUnitLendable(UnitInfo& unit) { return !IsInStrike(unit) && Task::IsUnitLendable(unit); }

bool TaskAttack::IsUnitUsable(UnitInfo& unit) { return !recon_unit && IsReconUnitUsable(&unit); }

/* An attack under way gives its units only to the defense and to what is more urgent, one of the defense only to the
 * latter, so that a better target elsewhere does not break it up. One that destroys nothing for MarchTurns no longer
 * holds them.
 */
bool TaskAttack::RefusesUnits(uint16_t task_priority) const {
    const uint16_t tier = task_priority & TASK_PRIORITY_MASK;
    const bool is_defense = tier <= TASK_PRIORITY_ATTACK_MOBILE || tier == TASK_PRIORITY_DEFENSE_RESERVE;

    return op_state > ATTACK_STATE_WAIT && GameManager_TurnCounter - march_turn < MarchTurns &&
           !(is_defense && tier < m_base_priority);
}

int32_t TaskAttack::GetCautionLevel(UnitInfo& unit) {
    int32_t result;

    if (unit.GetBaseValues()->GetAttribute(ATTRIB_MOVE_AND_FIRE) &&
        ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_AVERAGE) {
        if (unit.shots > 0) {
            result = CAUTION_LEVEL_AVOID_REACTION_FIRE;

        } else {
            result = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
        }

    } else {
        if (unit.ammo > 0 || op_state >= ATTACK_STATE_BOLD_SEARCH) {
            result = CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;

        } else {
            result = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
        }
    }

    return result;
}

uint16_t TaskAttack::GetPriority() const {
    TaskKillUnit* const task = GetCurrentTask();
    uint16_t result;

    if (task) {
        result = task->GetPriority();

    } else {
        result = m_base_priority + TASK_PRIORITY_TOLERANCE;
    }

    return result;
}

std::string TaskAttack::WriteStatusLog() const {
    TaskKillUnit* task = kill_unit_task.Get();

    if (task && !task->GetSpottedUnit()) {
        task = nullptr;
    }

    if (!task && secondary_targets.GetCount() > 0) {
        task = &secondary_targets[0];
    }

    if (task && !task->GetSpottedUnit()) {
        task = nullptr;
    }

    if (task) {
        Point position;
        const char* status = " ";

        switch (op_state) {
            case ATTACK_STATE_INIT: {
                status = "Init. attack on ";
            } break;

            case ATTACK_STATE_WAIT: {
                status = "Wait to attack ";
            } break;

            case ATTACK_STATE_GATHER_FORCES: {
                status = "Gather attack on ";
            } break;

            case ATTACK_STATE_ADVANCE: {
                status = "Adv. on ";
            } break;

            case ATTACK_STATE_ADVANCE_USING_TRANSPORT: {
                status = "Adv. w/trans. on ";
            } break;

            case ATTACK_STATE_NORMAL_SEARCH: {
                status = "Search for ";
            } break;

            case ATTACK_STATE_BOLD_SEARCH: {
                status = "Bold search for ";
            } break;

            case ATTACK_STATE_ATTACK: {
                status = "Attack ";
            } break;

            default: {
                SDL_assert(0);
            }
        }

        position = task->DeterminePosition();

        std::string result =
            std::format("{} {} at [{},{}]", status,
                        ResourceManager_GetUnit(task->GetSpottedUnit()->GetUnitType()).GetSingularName().data(),
                        position.x + 1, position.y + 1);

        if (leader) {
            result += std::format(", leader {} {} at [{},{}]",
                                  ResourceManager_GetUnit(leader->GetUnitType()).GetSingularName().data(),
                                  leader->unit_id, leader->grid_x + 1, leader->grid_y + 1);
        }

        return result;

    } else {
        return "Completed attack task.";
    }
}

#if !defined(NDEBUG)
std::string TaskAttack::GetCensus() {
    static const char* const state_names[] = {"init",      "wait",   "gather",      "advance",
                                              "transport", "search", "bold_search", "attack"};
    std::vector<UnitInfo*> escorts;
    int32_t unit_count = 0;
    int32_t unit_value = 0;
    int32_t escort_value = 0;
    int32_t projected_damage = 0;
    int32_t required_damage = 0;
    std::string target_name("none");

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            ++unit_count;
            unit_value += Ai_GetStrength(*it2);
        }

        (*it).GetEscorts(escorts);
        projected_damage += (*it).GetProjectedDamage();
        required_damage += (*it).GetRequiredDamage();
    }

    for (UnitInfo* escort : escorts) {
        escort_value += Ai_GetStrength(*escort);
    }

    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
        SpottedUnit* const target = kill_unit_task->GetSpottedUnit();
        const Point position = target->GetLastPosition();

        target_name = std::format("{} of team {} at [{},{}]",
                                  ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(),
                                  target->GetUnitTeam(), position.x + 1, position.y + 1);
    }

    return std::format(
        "priority=0x{:04X} state={} primary_targets={} kill_tasks={} units={} value={} escorts={} escort_value={} "
        "projected={} required={} fire={} recon={} target={}",
        GetPriority(), op_state <= ATTACK_STATE_ATTACK ? state_names[op_state] : "unknown", primary_targets.GetCount(),
        secondary_targets.GetCount(), unit_count, unit_value, escorts.size(), escort_value, projected_damage,
        required_damage, GetDefendersFire(), recon_unit ? "yes" : "no", target_name);
}
#endif /* !defined(NDEBUG) */

Rect* TaskAttack::GetBounds(Rect* bounds) {
    if (kill_unit_task) {
        kill_unit_task->GetBounds(bounds);

    } else {
        Task::GetBounds(bounds);
    }

    return bounds;
}

uint8_t TaskAttack::GetType() const { return TaskType_TaskAttack; }

bool TaskAttack::IsNeeded() { return primary_targets.GetCount() > 0; }

// an attack on a threat that reaches the team's buildings, or that is about to find a hidden unit, is urgent
bool TaskAttack::IsUrgent() { return m_base_priority == TASK_PRIORITY_ATTACK_MOBILE; }

void TaskAttack::AddUnit(UnitInfo& unit) {
    auto unit_type{unit.GetUnitType()};
    int32_t unit_index = managed_unit_types->Find(&unit_type);

    if (unit_index >= 0) {
        managed_unit_types.Remove(unit_index);
    }

    if (!recon_unit && IsReconUnitUsable(&unit)) {
        AILOG(log, "Task Attack: add spotter.");

        recon_unit = unit;
        unit.AddTask(this);

        if (!IsScheduledForTurnStart()) {
            TaskManager.AppendReminder(new (std::nothrow) class RemindTurnStart(*this));
        }

        Task_RemindMoveFinished(&unit, true);

        recon_unit->attack_site.x = 0;
        recon_unit->attack_site.y = 0;

    } else {
        TaskManager.ClearUnitTasksAndRemindAvailable(&unit);
    }
}

void TaskAttack::Init() {
    access_flags = MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT;

    TaskManager.AppendTask(primary_targets[0]);

    primary_targets[0].GetSpottedUnit()->SetTask(this);

    RemindTurnStart(true);
}

/* Whether the attack has had units for GiveUpTurns and destroyed nothing. One on enemies near the own buildings never
 * gives up, and a strike under way is carried out first.
 */
bool TaskAttack::IsHopeless() {
    return !IsUrgent() && !IsStrikeRunning() && GameManager_TurnCounter - success_turn >= GiveUpTurns;
}

/* Ends the attack, so that its units go where they can do more. Its targets get no new one for a while.
 */
void TaskAttack::GiveUp() {
    AILOG(log, "Task Attack: give up after {} turns without a kill.", GameManager_TurnCounter - success_turn);

    for (auto it = primary_targets.Begin(), it_end = primary_targets.End(); it != it_end; ++it) {
        if ((*it).GetSpottedUnit()) {
            (*it).GetSpottedUnit()->GiveUp();
        }
    }

    Finish();
}

int32_t TaskAttack::CountUnits() const {
    int32_t result = 0;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        result += (*it).GetUnits().GetCount();
    }

    return result;
}

/* Whether one of the units can fire at the target from where it stands. A target that dies out of reach of them all was
 * destroyed by others.
 */
bool TaskAttack::IsInReach(const SpottedUnit& target) const {
    bool result = false;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end && !result; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end && !result; ++it2) {
            result = AiAttack_CanAttack(it2->Get(), target);
        }
    }

    return result;
}

void TaskAttack::BeginTurn() {
    if (op_state <= ATTACK_STATE_WAIT) {
        march_turn = GameManager_TurnCounter;
    }

    if (op_state == ATTACK_STATE_INIT || !HasUnits()) {
        success_turn = GameManager_TurnCounter;
    }

    if (IsHopeless()) {
        GiveUp();

    } else {
        if (op_state == ATTACK_STATE_INIT || !Randomizer_Generate(21)) {
            unit_domains = EvaluateUnitDomains();
        }

        BeginStrikeTurn();

        // a running strike keeps its targets and members
        if (!IsStrikeRunning()) {
            AssessEnemyUnits();
        }

        attack_zone_reached = false;

        if (secondary_targets.GetCount()) {
            if (kill_unit_task && TaskAttack_IsMobile(*kill_unit_task) && choice_turn != GameManager_TurnCounter) {
                kill_unit_task = nullptr;
            }

            choice_turn = GameManager_TurnCounter;

            ChooseFirstTarget();
            UpdateReconUnit();
            EvaluateAttackReadiness();

            if (!support_attack_task && secondary_targets.GetCount() > 5) {
                support_attack_task = new (std::nothrow) TaskSupportAttack(this);

                TaskManager.AppendTask(*support_attack_task);
            }
        }

        ContinueStrike();
    }
}

void TaskAttack::ChildComplete(Task* task) {
    if (task->GetType() == TaskType_TaskKillUnit) {
        AILOG(log, "Task Attack: kill unit task is complete.");

        ATTACK_CENSUS_COUNT_KILL_TASK_END(m_team);

        secondary_targets.Remove(*dynamic_cast<TaskKillUnit*>(task));

        if (kill_unit_task == dynamic_cast<TaskKillUnit*>(task)) {
            kill_unit_task = nullptr;
        }

        if (secondary_targets.GetCount() > 0) {
            if (!kill_unit_task || !kill_unit_task->GetSpottedUnit()) {
                ChooseFirstTarget();
            }

        } else {
            Finish();
        }
    }
}

// a unit can strike a target this turn if it may attack it and fires at it now or from a site it reaches this turn
static bool TaskAttack_CanStrikeThisTurn(UnitInfo* unit, const SpottedUnit& target, int32_t caution_level) {
    const Point position = target.GetLastPosition();
    bool result = false;

    if (unit->hits > 0 && unit->shots > 0 && AiAttack_IsValidAttackTarget(unit, target)) {
        if (AiAttack_CanAttack(unit, target)) {
            result = true;

        } else if (unit->speed > 0) {
            const int32_t range = unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE);
            const int32_t reach = range + unit->speed;

            if (Access_GetSquaredDistance(unit, position) <= reach * reach) {
                Point site;
                int32_t projected_damage;

                result = AiAttack_ChooseSiteForAttacker(unit, position, &site, &projected_damage, caution_level, range,
                                                        true);
            }
        }
    }

    return result;
}

/* Gives the unit to another kill task of the attack. One that waits for its part of the strike or is on its way goes
 * on with it.
 */
void TaskAttack::HandOverUnit(UnitInfo& unit, TaskKillUnit& task) {
    StrikeOrder* order = FindStrikeOrder(unit);
    const bool is_strike_ahead = order && order->state != STRIKE_ORDER_IN_PLACE && IsOrderOpen(*order);

    AILOG(log, "{} at [{},{}] takes on {} at [{},{}].",
          ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data(), unit.grid_x + 1, unit.grid_y + 1,
          ResourceManager_GetUnit(task.GetSpottedUnit()->GetUnitType()).GetSingularName().data(),
          task.GetSpottedUnit()->GetLastPositionX() + 1, task.GetSpottedUnit()->GetLastPositionY() + 1);

    TaskManager.ClearUnitTasksAndRemindAvailable(&unit);
    task.AddUnit(unit);

    order = FindStrikeOrder(unit);

    if (order) {
        order->task = &task;

        if (is_strike_ahead) {
            order->state = STRIKE_ORDER_WAITS;
        }
    }

    Task_RemindMoveFinished(&unit, true);
}

/* The attack's kill task for the target, a new one without recruits when it has none. None when the target belongs to
 * another attack.
 */
TaskKillUnit* TaskAttack::GetKillTask(SpottedUnit& target) {
    TaskKillUnit* result = nullptr;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end && !result; ++it) {
        if ((*it).GetSpottedUnit() == &target) {
            result = it->Get();
        }
    }

    if (!result && !target.GetTask() && target.GetHits() > 0) {
        SmartPointer<TaskKillUnit> kill_task(new (std::nothrow) TaskKillUnit(this, &target, m_base_priority));

        kill_task->HoldRecruitsThisTurn();
        target.SetTask(this);
        secondary_targets.PushBack(*kill_task);
        TaskManager.AppendTask(*kill_task);

        result = kill_task.Get();
    }

    return result;
}

/* The units of a kill task that ends go on with the strike when they still have a part in it, for the kill task of
 * their target there.
 */
void TaskAttack::KeepStrikers(TaskKillUnit& task) {
    std::vector<UnitInfo*> strikers;

    for (auto it = task.GetUnits().Begin(), it_end = task.GetUnits().End(); it != it_end; ++it) {
        if (IsInStrike(*it)) {
            strikers.push_back(it->Get());
        }
    }

    for (UnitInfo* unit : strikers) {
        StrikeOrder* const order = FindStrikeOrder(*unit);
        TaskKillUnit* const next_task = order ? GetKillTask(*order->target) : nullptr;

        if (next_task && next_task != &task) {
            HandOverUnit(*unit, *next_task);
        }
    }
}

void TaskAttack::AddTargetsWithinReach(SmartList<UnitInfo>& units) {
    AILOG(log, "Task Attack: look for targets within reach.");

    for (auto it = AiPlayer_Teams[m_team].GetSpottedUnits().Begin(), it_end = AiPlayer_Teams[m_team].GetSpottedUnits().End();
         it != it_end && units.GetCount() > 0; ++it) {
        if ((*it).GetHits() > 0 && (!(*it).GetTask() || (*it).GetTask() == this) &&
            AiPlayer_Teams[m_team].IsEnemyTeam((*it).GetUnitTeam()) &&
            (((*it).GetUnitFlags() & (MOBILE_LAND_UNIT | MOBILE_SEA_UNIT | MOBILE_AIR_UNIT)) ||
             (*it).GetValues()->GetAttribute(ATTRIB_ATTACK) > 0)) {
            SmartList<UnitInfo> strikers;
            int32_t projected_damage = 0;

            for (auto it2 = units.Begin(), it2_end = units.End(); it2 != it2_end; ++it2) {
                if (TaskAttack_CanStrikeThisTurn(it2->Get(), *it, GetCautionLevel(*it2))) {
                    strikers.PushBack(*it2);
                    projected_damage += TaskKillUnit::GetProjectedDamage(it2->Get(), *it);
                }
            }

            if (strikers.GetCount() > 0) {
                SmartPointer<TaskKillUnit> kill_task(new (std::nothrow) TaskKillUnit(this, it->Get(), m_base_priority));

                // the units on site alone must be able to destroy the target
                if (projected_damage >= kill_task->GetRequiredDamage()) {
                    AILOG_LOG(log, "Add {} at [{},{}].",
                              ResourceManager_GetUnit((*it).GetUnitType()).GetSingularName().data(),
                              (*it).GetLastPositionX() + 1, (*it).GetLastPositionY() + 1);

                    kill_task->HoldRecruitsThisTurn();
                    (*it).SetTask(this);
                    secondary_targets.PushBack(*kill_task);
                    TaskManager.AppendTask(*kill_task);

                    for (auto it2 = strikers.Begin(), it2_end = strikers.End(); it2 != it2_end; ++it2) {
                        HandOverUnit(*it2, *kill_task);
                        units.Remove(*it2);
                    }
                }
            }
        }
    }
}

void TaskAttack::PressOn(TaskKillUnit& task) {
    SmartList<UnitInfo> units;

    KeepStrikers(task);

    for (auto it = task.GetUnits().Begin(), it_end = task.GetUnits().End(); it != it_end; ++it) {
        if ((*it).hits > 0 && (*it).shots > 0) {
            units.PushBack(*it);
        }
    }

    if (units.GetCount() > 0) {
        SmartList<UnitInfo> remaining;

        AILOG(log, "Task Attack: press on after a kill.");

        // the attack's own targets come first
        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            bool is_handed_over = false;

            for (auto it2 = secondary_targets.Begin(), it2_end = secondary_targets.End(); it2 != it2_end; ++it2) {
                SpottedUnit* target = (*it2).GetSpottedUnit();

                if (it2->Get() != &task && target &&
                    TaskAttack_CanStrikeThisTurn(it->Get(), *target, GetCautionLevel(*it))) {
                    HandOverUnit(*it, *it2);
                    is_handed_over = true;
                    break;
                }
            }

            if (!is_handed_over) {
                remaining.PushBack(*it);
            }
        }

        // the others take on enemies within reach that they can destroy this turn
        if (remaining.GetCount() > 0) {
            AddTargetsWithinReach(remaining);
        }
    }
}

/* The attack's target nearest to the unit that it may fight and gets to, without the lost one. Those that have units
 * enough come last.
 */
TaskKillUnit* TaskAttack::FindNextTarget(UnitInfo& unit, const SpottedUnit& lost_target) {
    TaskKillUnit* result = nullptr;
    int32_t minimum_distance = INT32_MAX;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        SpottedUnit* const target = (*it).GetSpottedUnit();

        if (target && target != &lost_target && (*it).IsTypeUsable(unit.GetUnitType())) {
            const int32_t distance =
                Access_GetSquaredDistance(&unit, target->GetLastPosition()) + ((*it).IsNeeded() ? 0 : INT32_MAX / 2);

            if (distance < minimum_distance && (*it).IsWayOpen(unit)) {
                result = it->Get();
                minimum_distance = distance;
            }
        }
    }

    return result;
}

/* Takes on the enemy building or Constructor nearest to the lost target that no task has yet and none gave up, for a
 * sweep the nearest unit of any type. False when there is none within range.
 */
bool TaskAttack::AddNextTarget(const SpottedUnit& lost_target) {
    AiPlayer& player = AiPlayer_Teams[m_team];
    SpottedUnit* target = nullptr;
    int32_t minimum_distance = NextTargetRange * NextTargetRange + 1;

    for (auto it = player.GetSpottedUnits().Begin(), it_end = player.GetSpottedUnits().End(); it != it_end; ++it) {
        const int32_t distance = Access_GetSquaredDistance((*it).GetLastPosition(), lost_target.GetLastPosition());

        if (distance < minimum_distance && it->Get() != &lost_target && !(*it).GetTask() && (*it).GetHits() > 0 &&
            (((*it).GetUnitFlags() & BUILDING) || (*it).GetUnitType() == CONSTRCT || IsSwept(*it)) &&
            player.IsEnemyTeam((*it).GetUnitTeam()) && !(*it).IsGivenUp()) {
            target = it->Get();
            minimum_distance = distance;
        }
    }

    if (target) {
        SmartPointer<TaskKillUnit> kill_task(new (std::nothrow) TaskKillUnit(this, target, m_base_priority));

        AILOG(log, "Task Attack: next target {} at [{},{}].",
              ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(), target->GetLastPositionX() + 1,
              target->GetLastPositionY() + 1);

        target->SetTask(this);
        primary_targets.PushBack(*kill_task);
        secondary_targets.PushBack(*kill_task);
        TaskManager.AppendTask(*kill_task);
    }

    return target != nullptr;
}

/* Adds the units of the kill task that can go on with the attack: with ammunition for a salvo and no repair due.
 */
static void TaskAttack_AddFitUnits(TaskKillUnit& task, std::vector<UnitInfo*>& units) {
    for (auto it = task.GetUnits().Begin(), it_end = task.GetUnits().End(); it != it_end; ++it) {
        if ((*it).hits > 0 && (*it).ammo >= (*it).GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) &&
            !Task_IsRepairDue(it->Get(), false)) {
            units.push_back(it->Get());
        }
    }
}

/* Each of the units takes on the nearest target that it may fight. When no target needs it, the attack takes on
 * further ones around the lost target, until one of them is of no use to a unit. Units without a target are given back.
 */
void TaskAttack::PassOnUnits(const std::vector<UnitInfo*>& units, const SpottedUnit& lost_target) {
    bool is_searching = true;

    for (UnitInfo* unit : units) {
        TaskKillUnit* next_task = FindNextTarget(*unit, lost_target);

        if (is_searching && (!next_task || !next_task->IsNeeded())) {
            is_searching = AddNextTarget(lost_target);

            if (is_searching) {
                next_task = FindNextTarget(*unit, lost_target);
                is_searching = next_task && next_task->IsNeeded();
            }
        }

        if (next_task) {
            HandOverUnit(*unit, *next_task);
        }
    }
}

void TaskAttack::KeepUnits(TaskKillUnit& task) {
    std::vector<UnitInfo*> units;

    march_turn = GameManager_TurnCounter;

    if (IsInReach(*task.GetSpottedUnit())) {
        success_turn = GameManager_TurnCounter;
    }

    TaskAttack_AddFitUnits(task, units);

    if (!units.empty()) {
        AILOG(log, "Task Attack: keep the units after a kill.");

        PassOnUnits(units, *task.GetSpottedUnit());
    }
}

void TaskAttack::SetSweep(bool value) {
    TaskKillUnit* const task = GetCurrentTask();

    is_sweep = value;

    if (task) {
        target_team = task->GetSpottedUnit()->GetUnitTeam();
    }
}

bool TaskAttack::IsSweep() const { return is_sweep; }

bool TaskAttack::IsSweepOf(uint16_t team) const { return is_sweep && target_team == team; }

/* Whether the target belongs to the team that the attack sweeps away.
 */
bool TaskAttack::IsSwept(const SpottedUnit& target) const {
    return is_sweep && target.GetUnitTeam() == target_team &&
           !(target.GetUnitFlags() & (CONNECTOR_UNIT | GROUND_COVER));
}

void TaskAttack::GetKillTasks(std::vector<SmartPointer<TaskKillUnit>>& tasks) const {
    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        if ((*it).GetSpottedUnit()) {
            tasks.push_back(*it);
        }
    }
}

bool TaskAttack::HasUnits() const {
    bool result = false;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end && !result; ++it) {
        result = (*it).GetUnits().GetCount() > 0;
    }

    return result;
}

void TaskAttack::EndTurn() {
    EvaluateAttackReadiness();

    if (recon_unit && recon_unit->speed > 0) {
        Task_RemindMoveFinished(&*recon_unit, true);
    }

    if (support_attack_task) {
        for (auto it = support_attack_task->GetUnits().Begin(), it_end = support_attack_task->GetUnits().End();
             it != it_end; ++it) {
            if ((*it).speed > 0 && Task_IsReadyToTakeOrders(it->Get()) && (*it).GetTask() == this) {
                Task_RemindMoveFinished(it->Get(), true);
            }
        }
    }

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            if ((*it2).speed > 0 && Task_IsReadyToTakeOrders(it2->Get()) && (*it2).GetTask() == this) {
                Task_RemindMoveFinished(it2->Get(), true);
            }
        }
    }
}

bool TaskAttack::ExchangeOperator(UnitInfo& unit) {
    bool result;

    if (recon_unit && kill_unit_task) {
        Point position = kill_unit_task->DeterminePosition();

        if (Access_GetSquaredDistance(&unit, position) < Access_GetSquaredDistance(&*recon_unit, position) &&
            IsReconUnitUsable(&unit)) {
            SmartPointer<UnitInfo> copy(recon_unit);

            if (leader == recon_unit) {
                leader->RemoveDelayedTask(this);
                leader = unit;
                leader->AddDelayedTask(this);
            }

            recon_unit = unit;

            unit.AddTask(this);

            unit.attack_site.x = 0;
            unit.attack_site.y = 0;

            Task_RemindMoveFinished(&unit);

            TaskManager.ClearUnitTasksAndRemindAvailable(&*copy);

            result = true;

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

bool TaskAttack::Execute(UnitInfo& unit) {
    bool result;

    if (secondary_targets.GetCount() > 0) {
        if (unit.speed > 0 && unit.IsReadyForOrders(this)) {
            AILOG(log, "Task Attack: move finished.");

            if (Task_IsRepairDue(&unit, leader == unit || recon_unit == unit)) {
                unit.RemoveTasks();

                SmartPointer<Task> repair_task(new (std::nothrow) TaskRepair(&unit));

                TaskManager.AppendTask(*repair_task);

                result = true;

            } else {
                result = MoveCombatUnit(this, &unit);
            }

        } else {
            result = false;
        }

    } else {
        RemoveUnit(unit);
        unit.RemoveTask(this);

        result = false;
    }

    return result;
}

void TaskAttack::RemoveSelf() {
    if (support_attack_task) {
        support_attack_task->RemoveSelf();
    }

    if (leader) {
        leader->RemoveDelayedTask(this);
        TaskManager.ClearUnitTasksAndRemindAvailable(&*leader);
    }

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        (*it).GetSpottedUnit()->SetTask(nullptr);
        (*it).RemoveSelf();
    }

    primary_targets.Clear();
    secondary_targets.Clear();
    kill_unit_task = nullptr;
    m_parent = nullptr;
    support_attack_task = nullptr;
    leader = nullptr;
    leader_task = nullptr;
    recon_unit = nullptr;
    strike_orders.clear();
    member_waits.clear();

    TaskManager.RemoveTask(*this);
}

void TaskAttack::RemoveUnit(UnitInfo& unit) {
    if (recon_unit == unit) {
        recon_unit = nullptr;
    }

    if (leader == unit) {
        leader->RemoveDelayedTask(this);
        leader = nullptr;
        leader_task = nullptr;
    }

    if (!IsScheduledForTurnStart()) {
        TaskManager.AppendReminder(new (std::nothrow) class RemindTurnStart(*this));
    }
}

uint32_t TaskAttack::GetAccessFlags() const { return access_flags; }

int32_t TaskAttack::GetHighestScan() {
    int32_t unit_scan = 0;

    if (recon_unit) {
        unit_scan = recon_unit->GetBaseValues()->GetAttribute(ATTRIB_SCAN);
    }

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            int32_t scan = (*it2).GetBaseValues()->GetAttribute(ATTRIB_SCAN);

            if (scan > unit_scan) {
                unit_scan = scan;
            }
        }
    }

    return unit_scan;
}

/* The members wait out of the enemies' fire until the group strikes, only the leader goes on. A member that gets no
 * part in a strike moves up after some turns, as far as it survives.
 */
bool TaskAttack::MoveCombatUnit(Task* task, UnitInfo* unit) {
    const bool is_alone = DecidesAlone(*unit);
    int32_t caution_level;
    bool result;

    AILOG(log, "Task Attack: move combat unit.");

    if (op_state > ATTACK_STATE_GATHER_FORCES && (is_alone || leader == unit)) {
        caution_level = CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;

    } else {
        caution_level = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
    }

    if (Task_RetreatFromDanger(task, unit, caution_level)) {
        result = true;

    } else {
        if (op_state >= ATTACK_STATE_ATTACK && unit->ammo > 0) {
            if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
                Point site;
                Point position = kill_unit_task->DeterminePosition();
                int32_t unit_range = unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE) +
                                     unit->GetBaseValues()->GetAttribute(ATTRIB_SPEED);
                int32_t projected_damage;

                if (Access_GetSquaredDistance(unit, position) <= unit_range * unit_range) {
                    unit_range = unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE);
                }

                if (AiAttack_ChooseSiteForAttacker(unit, position, &site, &projected_damage,
                                                   CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, unit_range)) {
                    unit->attack_site = site;

                    if (unit->grid_x == unit->attack_site.x && unit->grid_y == unit->attack_site.y) {
                        return false;
                    }

                    if (projected_damage < (is_alone ? unit->hits : 1)) {
                        SmartPointer<TaskMove> move_task(
                            new (std::nothrow) TaskMove(unit, task, 0, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, site,
                                                        &TaskTransport_MoveFinishedCallback));

                        TaskManager.AppendTask(*move_task);

                        return true;
                    }

                    const uint8_t strike = is_alone ? Strike(task, unit, site) : STRIKE_NONE;

                    if (strike == STRIKE_MOVE) {
                        return true;
                    }

                    if (strike == STRIKE_HOLD) {
                        return false;
                    }

                    AILOG_LOG(log, "Attack square found, but it's too dangerous.");

                } else {
                    // the unit waits with the group like a unit whose square is too dangerous; given away, it would be
                    // taken back at once by its kill task, which still needs it
                    AILOG_LOG(log, "Attack with {} impossible, no free square in range.",
                              ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data());
                }

            } else {
                return false;
            }
        }

        if (DetermineLeader()) {
            if (leader != unit) {
                if (Task_IsReadyToTakeOrders(&*leader)) {
                    if (unit->grid_x == unit->attack_site.x && unit->grid_y == unit->attack_site.y) {
                        result = false;

                    } else {
                        AILOG_LOG(log, "Grouping unit with {} at [{},{}]",
                                  ResourceManager_GetUnit(leader->GetUnitType()).GetSingularName().data(),
                                  leader->grid_x + 1, leader->grid_y + 1);

                        if (Access_GetApproximateDistance(&*leader, unit) / 2 >
                            unit->GetBaseValues()->GetAttribute(ATTRIB_SPEED)) {
                            if (MoveUnit(task, unit, GetLeaderDestination(), caution_level)) {
                                result = true;

                            } else {
                                EvaluateAttackReadiness();

                                result = false;
                            }

                        } else {
                            FindNewSiteForUnit(unit);

                            if (unit->grid_x == unit->attack_site.x && unit->grid_y == unit->attack_site.y) {
                                EvaluateAttackReadiness();

                                result = false;

                            } else {
                                SmartPointer<TaskMove> move_task(
                                    new (std::nothrow) TaskMove(unit, task, 0, caution_level, unit->attack_site,
                                                                &TaskTransport_MoveFinishedCallback));

                                move_task->SetFinishOnArrival(true);

                                TaskManager.AppendTask(*move_task);

                                result = true;
                            }
                        }
                    }

                } else {
                    result = false;
                }

            } else {
                result = PlanMoveForReconUnit();
            }

        } else {
            result = false;
        }
    }

    return result;
}

/* A member that can stop on a strike site ahead of the strike, valued by the reaction shots it draws per cost.
 */
struct TaskAttack_Fodder {
    UnitInfo* unit;
    Task* task;
    int32_t shots;
    int32_t cost;
    int32_t value;
};

static bool TaskAttack_IsBetterFodder(const TaskAttack_Fodder& fodder, const TaskAttack_Fodder& other) {
    return fodder.value > other.value || (fodder.value == other.value && fodder.unit->GetId() < other.unit->GetId());
}

/* The team sees the shots of the defenders in its sight fall; the others count with all their shots again.
 */
static void TaskAttack_ForgetHiddenReactors(std::vector<ThreatModel::Reactor>& reactors) {
    std::vector<ThreatModel::Reactor> visible_reactors;

    for (const ThreatModel::Reactor& reactor : reactors) {
        if (reactor.record->IsVisible()) {
            visible_reactors.push_back(reactor);
        }
    }

    reactors.swap(visible_reactors);
}

/* A strike on the current target from a site whose fire the unit cannot take otherwise: the unit moves in and fires in
 * this turn when the mines on the site, the reaction fire it draws there and next turn's fire stay below its hits,
 * next turn's fire without the target if the attack can destroy it in this turn. While the defenders' reaction shots
 * are too many, other members stop there first to draw them.
 */
uint8_t TaskAttack::Strike(Task* task, UnitInfo* unit, Point site) {
    SpottedUnit* const target = kill_unit_task->GetSpottedUnit();
    CostMaps cost_maps;
    int32_t shots = 0;
    uint8_t result = STRIKE_NONE;

    if (fodder_turn != GameManager_TurnCounter) {
        fodder_units.Clear();
        fodder_turn = GameManager_TurnCounter;
        fodder_cost = 0;
    }

    if (AiAttack_IsValidAttackTarget(unit, *target)) {
        shots = TurnReach(unit, cost_maps).GetShotsLeft(site);
    }

    if (shots > 0) {
        std::vector<const SpottedUnit*> destroyed;

        if (GetStrikeDamage() >= target->GetHits()) {
            destroyed.push_back(target);
        }

        const int32_t mine_damage = AiPlayer_Teams[m_team].GetMineDamage(unit, site);
        const int32_t next_turn_fire = AiPlayer_Teams[m_team].GetNextTurnFire(unit, site, destroyed);

        if (mine_damage + next_turn_fire < unit->hits) {
            std::vector<ThreatModel::Reactor> reactors;
            const int32_t reaction_fire = AiPlayer_Teams[m_team].SimulateStop(unit, site, shots, reactors).damage;

            if (mine_damage + reaction_fire + next_turn_fire < unit->hits) {
                AILOG(log,
                      "Strike on {} with {} from [{},{}]: mines {}, reaction fire {}, next turn's fire {}{}, hits {}.",
                      ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(),
                      ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data(), site.x + 1, site.y + 1,
                      mine_damage, reaction_fire, next_turn_fire, destroyed.empty() ? "" : " without the target",
                      unit->hits);

                SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                    unit, task, 0, CAUTION_LEVEL_AVOID_REACTION_FIRE, site, &TaskTransport_MoveFinishedCallback));

                TaskManager.AppendTask(*move_task);

                result = STRIKE_MOVE;

            } else if (IsFodderMoving()) {
                AILOG(log, "Strike on {} from [{},{}] waits for the units that draw fire.",
                      ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(), site.x + 1, site.y + 1);

                result = STRIKE_HOLD;

            } else if (SendFodder(unit, site, shots, mine_damage + next_turn_fire, cost_maps)) {
                result = STRIKE_HOLD;
            }
        }
    }

    return result;
}

/* Members stop on the strike site ahead of the unit to draw the defenders' reaction shots, the most shots per cost
 * first. The first goes when enough of them spend the shots that the team will see fall, and those the simulation
 * loses in this turn cost no more than the target. They go one at a time, as each stop shows the shots left.
 */
bool TaskAttack::SendFodder(UnitInfo* unit, Point site, int32_t shots, int32_t site_damage, CostMaps& cost_maps) {
    const SpottedUnit* const target = kill_unit_task->GetSpottedUnit();
    const int32_t target_cost = target->GetNormalRateBuildCost();
    std::vector<TaskAttack_Fodder> candidates;
    std::vector<ThreatModel::Reactor> reactors;
    int32_t lost_cost = 0;
    size_t count = 0;
    bool is_enough = false;
    bool result = false;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            UnitInfo* const member = it2->Get();
            const int32_t risk_level = ThreatModel::GetRiskLevel(member);
            const int32_t limit = TurnReach::GetLimit(member);

            if (member != unit && member->speed > 0 && member->hits > 0 && risk_level != 2 && risk_level < 4 &&
                fodder_units.Find(*member) == fodder_units.End() && member->IsReadyForOrders(it->Get()) &&
                Access_GetSquaredDistance(member, site) <= limit * limit &&
                Access_IsAccessible(member->GetUnitType(), m_team, site.x, site.y, AccessModifier_SameClassBlocks)) {
                const TurnReach reach(member, cost_maps);
                const int32_t member_shots = reach.GetShotsLeft(site);
                std::vector<ThreatModel::Reactor> own_reactors;
                const ThreatModel::StopResult stop =
                    AiPlayer_Teams[m_team].SimulateStop(member, site, member_shots, own_reactors);

                if (reach.GetSpeedLeft(site) >= 0 && stop.shots > 0) {
                    const ResourceID unit_type = member->GetUnitType();
                    const int32_t cost =
                        std::max(1, UnitInfo_GetNormalRateBuildCost(
                                        unit_type, member->flags,
                                        UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], unit_type)));

                    candidates.push_back({member, it->Get(), member_shots, cost, (stop.shots * 1024) / cost});
                }
            }
        }
    }

    std::sort(candidates.begin(), candidates.end(), &TaskAttack_IsBetterFodder);

    while (count < candidates.size() && !is_enough && fodder_cost + lost_cost <= target_cost) {
        const TaskAttack_Fodder& fodder = candidates[count];

        if (AiPlayer_Teams[m_team].SimulateStop(fodder.unit, site, fodder.shots, reactors).is_destroyed) {
            lost_cost += fodder.cost;
        }

        ++count;

        std::vector<ThreatModel::Reactor> known_reactors(reactors);

        TaskAttack_ForgetHiddenReactors(known_reactors);

        is_enough =
            fodder_cost + lost_cost <= target_cost &&
            AiPlayer_Teams[m_team].SimulateStop(unit, site, shots, known_reactors).damage + site_damage < unit->hits;
    }

    if (is_enough) {
        const TaskAttack_Fodder& fodder = candidates.front();

        AILOG(log, "{} draws the reaction fire at [{},{}] ahead of {}, the first of {} units; losses {}, target {}.",
              ResourceManager_GetUnit(fodder.unit->GetUnitType()).GetSingularName().data(), site.x + 1, site.y + 1,
              ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data(), count, fodder_cost + lost_cost,
              target_cost);

        SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(fodder.unit, fodder.task, 0, CAUTION_LEVEL_NONE,
                                                                     site, &FodderMoveFinishedCallback));

        fodder.unit->attack_site = site;
        fodder_units.PushBack(*fodder.unit);
        fodder_cost += fodder.cost;

        TaskManager.AppendTask(*move_task);

        result = true;
    }

    return result;
}

/* Whether a member sent to draw fire is still on its way.
 */
bool TaskAttack::IsFodderMoving() {
    for (auto it = fodder_units.Begin(), it_end = fodder_units.End(); it != it_end; ++it) {
        if ((*it).hits > 0 && (*it).GetTask() &&
            ((*it).GetTask()->GetType() == TaskType_TaskMove || (*it).GetTask()->GetType() == TaskType_TaskFindPath)) {
            return true;
        }
    }

    return false;
}

/* The damage the members can deal to the current target in this turn, without the members sent to draw fire.
 */
int32_t TaskAttack::GetStrikeDamage() {
    const SpottedUnit& target = *kill_unit_task->GetSpottedUnit();
    int32_t result = 0;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            if ((*it2).shots > 0 && (*it2).ammo > 0 && fodder_units.Find(*it2) == fodder_units.End() &&
                AiAttack_IsValidAttackTarget(it2->Get(), target)) {
                result += AiPlayer_CalculateProjectedDamage(it2->Get(), target, CAUTION_LEVEL_AVOID_REACTION_FIRE);
            }
        }
    }

    return result;
}

/* The member that drew fire gets its orders again, and so do the other members, once the reactions are over.
 */
void TaskAttack::FodderMoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    TaskAttack* const attack_task = dynamic_cast<TaskAttack*>(task->GetParent());

    TaskTransport_MoveFinishedCallback(task, unit, result);

    if (attack_task) {
        attack_task->MoveUnits();
    }
}

/* Whether the unit of the kill task can take part in a strike now.
 */
static bool TaskAttack_IsReadyToStrike(UnitInfo* unit, Task* task) {
    return unit->shots > 0 && unit->ammo > 0 && unit->IsReadyForOrders(task) &&
           !UnitInfo_IsStealthUnitType(unit->GetUnitType()) && !Task_IsRepairDue(unit, false);
}

int32_t TaskAttack::CountReadyMembers() {
    int32_t result = 0;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            if (TaskAttack_IsReadyToStrike(it2->Get(), it->Get())) {
                ++result;
            }
        }
    }

    return result;
}

int32_t TaskAttack::GetWait(const UnitInfo& unit) const {
    int32_t result = 0;

    for (const MemberWait& wait : member_waits) {
        if (wait.unit.Get() == &unit) {
            result = wait.turns;
        }
    }

    return result;
}

/* Counts one more turn for each member while the attack is at its target.
 */
void TaskAttack::CountWaits() {
    std::vector<UnitInfo*> members;
    std::vector<MemberWait> waits;

    if (op_state >= ATTACK_STATE_NORMAL_SEARCH) {
        GetMembers(members);

        if (recon_unit) {
            members.push_back(recon_unit.Get());
        }

        for (UnitInfo* member : members) {
            waits.push_back({member, GetWait(*member) + 1});
        }
    }

    member_waits.swap(waits);
}

/* The member has a part in a strike, so its count starts anew in the next turn.
 */
void TaskAttack::RestartWait(UnitInfo& unit) {
    bool is_found = false;

    for (MemberWait& wait : member_waits) {
        if (wait.unit.Get() == &unit) {
            wait.turns = -1;
            is_found = true;
        }
    }

    if (!is_found) {
        member_waits.push_back({&unit, -1});
    }
}

/* The first call in a turn counts how long the members have waited and ends the strike of the turn before, whose
 * members that are still on their way get new orders.
 */
void TaskAttack::BeginStrikeTurn() {
    if (plan_turn != GameManager_TurnCounter) {
        std::vector<StrikeOrder> last_orders;

        last_orders.swap(strike_orders);

        plan_turn = GameManager_TurnCounter;
        plan_count = 0;
        planned_members = 0;

        CountWaits();

        for (const StrikeOrder& order : last_orders) {
            if (IsStrikeMoving(order)) {
                AILOG(log, "Task Attack: {} did not get to its strike site in time.",
                      ResourceManager_GetUnit(order.unit->GetUnitType()).GetSingularName().data());

                Task_RemoveMovementTasks(order.unit.Get());
            }
        }
    }
}

/* Orders a strike of the members that are ready, false when none is worth its losses.
 */
bool TaskAttack::PlanStrike() {
    StrikePlanner planner(m_team);
    bool result = false;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            if (TaskAttack_IsReadyToStrike(it2->Get(), it->Get())) {
                planner.AddUnit(it2->Get(), it->Get());
            }
        }
    }

    planner.FindTargets(kill_unit_task ? kill_unit_task->GetSpottedUnit() : nullptr);

    const StrikePlanner::Plan plan(planner.FindPlan());

    if (!plan.parts.empty()) {
        AILOG(log, "Strike turn {} team {} attack {}: members {} of {} targets {} of {} value {} losses {}.",
              GameManager_TurnCounter, m_team, GetId(), plan.parts.size(), planner.GetUnitCount(), plan.target_count,
              planner.GetTargetCount(), plan.gain, plan.loss);

        strike_orders.clear();
        strike_turn = GameManager_TurnCounter;

        for (const StrikePlanner::Part& part : plan.parts) {
            strike_orders.push_back({part.unit, part.task, part.target, part.site, part.is_first, STRIKE_ORDER_WAITS});
            RestartWait(*part.unit);

            AILOG_LOG(log, "{} {} at [{},{}] to [{},{}] against {} {} at [{},{}]{}.",
                      ResourceManager_GetUnit(part.unit->GetUnitType()).GetSingularName().data(), part.unit->GetId(),
                      part.unit->grid_x + 1, part.unit->grid_y + 1, part.site.x + 1, part.site.y + 1,
                      ResourceManager_GetUnit(part.target->GetUnitType()).GetSingularName().data(),
                      part.target->GetUnitId(), part.target->GetLastPositionX() + 1,
                      part.target->GetLastPositionY() + 1, part.is_first ? ", first" : "");
        }

        result = true;
    }

    return result;
}

TaskAttack::StrikeOrder* TaskAttack::FindStrikeOrder(const UnitInfo& unit) {
    StrikeOrder* result = nullptr;

    if (strike_turn == GameManager_TurnCounter) {
        for (StrikeOrder& order : strike_orders) {
            if (order.unit.Get() == &unit) {
                result = &order;
            }
        }
    }

    return result;
}

bool TaskAttack::IsStrikeMoving(const StrikeOrder& order) const {
    UnitInfo* const unit = order.unit.Get();
    bool result = false;

    if (order.state == STRIKE_ORDER_MOVES && unit->hits > 0 && AiAttack_GetAttackTask(unit) == this) {
        for (auto it = unit->GetTasks().Begin(), it_end = unit->GetTasks().End(); it != it_end; ++it) {
            if ((*it).GetType() == TaskType_TaskMove) {
                result = true;
            }
        }
    }

    return result;
}

/* Whether the member still has its part of the strike before it: its target stands, and it waits for its wave, is on
 * its way or can fire.
 */
bool TaskAttack::IsOrderOpen(const StrikeOrder& order) const {
    UnitInfo* const unit = order.unit.Get();

    return unit->hits > 0 && order.target->GetHits() > 0 && AiAttack_GetAttackTask(unit) == this &&
           (order.state == STRIKE_ORDER_WAITS || IsStrikeMoving(order) ||
            (unit->shots > 0 && unit->ammo > 0 && order.target->IsVisible() &&
             AiAttack_CanAttack(unit, *order.target)));
}

bool TaskAttack::IsInStrike(const UnitInfo& unit) {
    StrikeOrder* const order = FindStrikeOrder(unit);

    return order && IsOrderOpen(*order);
}

bool TaskAttack::IsStriking(UnitInfo* unit) {
    TaskAttack* const attack = AiAttack_GetAttackTask(unit);

    return attack && attack->IsInStrike(*unit);
}

bool TaskAttack::IsStrikeRunning() const {
    bool result = false;

    if (strike_turn == GameManager_TurnCounter) {
        for (const StrikeOrder& order : strike_orders) {
            if (IsOrderOpen(order)) {
                result = true;
            }
        }
    }

    return result;
}

/* Whether a member of the first wave still waits for its start or is on its way.
 */
bool TaskAttack::IsFirstWaveUnderway() const {
    bool result = false;

    for (const StrikeOrder& order : strike_orders) {
        if (order.is_first && order.state != STRIKE_ORDER_IN_PLACE && IsOrderOpen(order)) {
            result = true;
        }
    }

    return result;
}

/* Sends the waiting members of the wave that can take orders to their sites. One that stands on its site fires.
 */
void TaskAttack::StartWave(bool is_first) {
    for (size_t i = 0; i < strike_orders.size(); ++i) {
        const StrikeOrder order(strike_orders[i]);
        UnitInfo* const unit = order.unit.Get();

        if (order.is_first == is_first && order.state == STRIKE_ORDER_WAITS && IsOrderOpen(order) &&
            unit->IsReadyForOrders(order.task.Get())) {
            const bool is_on_site = unit->grid_x == order.site.x && unit->grid_y == order.site.y;

            strike_orders[i].state = is_on_site ? STRIKE_ORDER_IN_PLACE : STRIKE_ORDER_MOVES;
            unit->attack_site = order.site;

            if (is_on_site) {
                AiAttack_EvaluateAttack(unit, false);

            } else {
                SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                    unit, order.task.Get(), 0, CAUTION_LEVEL_NONE, order.site, &StrikeMoveFinishedCallback));

                move_task->SetFinishOnArrival(true);

                TaskManager.AppendTask(*move_task);
            }
        }
    }
}

/* Starts the first wave, and the second one once the first stands.
 */
void TaskAttack::ContinueStrike() {
    if (strike_turn == GameManager_TurnCounter) {
        StartWave(true);

        if (!IsFirstWaveUnderway()) {
            StartWave(false);
        }
    }
}

/* The other members in place fire at their targets, as the reactions to the unit may have held them back.
 */
void TaskAttack::FireInPlace(const UnitInfo& unit) {
    for (size_t i = 0; i < strike_orders.size(); ++i) {
        const StrikeOrder order(strike_orders[i]);

        if (order.unit.Get() != &unit && order.state == STRIKE_ORDER_IN_PLACE && order.unit->shots > 0 &&
            order.unit->IsReadyForOrders(order.task.Get()) && order.target->IsVisible() &&
            AiAttack_CanAttack(order.unit.Get(), *order.target)) {
            AiAttack_EvaluateAttack(order.unit.Get(), false);
        }
    }
}

/* The member fires from its site, and the strike goes on. One whose move was taken away gets new orders.
 */
void TaskAttack::StrikeMoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    SmartPointer<Task> parent(task->GetParent());
    TaskAttack* const attack = dynamic_cast<TaskAttack*>(parent.Get());
    StrikeOrder* const order = attack ? attack->FindStrikeOrder(*unit) : nullptr;

    if (order) {
        order->state = STRIKE_ORDER_IN_PLACE;
    }

    if (unit->hits > 0) {
        if (result != TASKMOVE_RESULT_CANCELLED && unit->shots > 0) {
            AiAttack_EvaluateAttack(unit, false);
        }

        Task_RemindMoveFinished(unit, true);
    }

    if (order) {
        if (result != TASKMOVE_RESULT_CANCELLED) {
            attack->FireInPlace(*unit);
            attack->ContinueStrike();

        } else if (!attack->IsScheduledForTurnStart()) {
            TaskManager.AppendReminder(new (std::nothrow) class RemindTurnStart(*attack));
        }
    }
}

bool TaskAttack::DecidesAlone(const UnitInfo& unit) const { return GetWait(unit) >= WaitLimit; }

bool TaskAttack::ExecuteStrike(TaskKillUnit& task, UnitInfo& unit, bool* has_orders) {
    StrikeOrder* order;
    bool result = false;

    BeginStrikeTurn();

    order = FindStrikeOrder(unit);

    if (order) {
        order->task = &task;
    }

    if (plan_count < PlanLimit && !IsStrikeRunning()) {
        const int32_t member_count = CountReadyMembers();

        if (member_count > planned_members) {
            ++plan_count;

            // the members that are left over may strike as well
            planned_members = PlanStrike() ? 0 : member_count;
        }
    }

    ContinueStrike();

    order = FindStrikeOrder(unit);

    if (order) {
        if (unit.GetTask() != &task) {
            // the strike has just sent it on its way
            *has_orders = true;
            result = true;

        } else if (IsOrderOpen(*order)) {
            if (order->state == STRIKE_ORDER_WAITS) {
                *has_orders = false;
                result = true;

            } else if (AiAttack_EvaluateAttack(&unit, false)) {
                *has_orders = true;
                result = true;
            }
        }
    }

    return result;
}

SpottedUnit* TaskAttack::FindStrikeTarget(UnitInfo* unit) {
    SpottedUnit* result = nullptr;

    for (auto it = unit->GetTasks().Begin(), it_end = unit->GetTasks().End(); it != it_end && !result; ++it) {
        if ((*it).GetType() == TaskType_TaskKillUnit) {
            TaskAttack* const attack = dynamic_cast<TaskAttack*>((*it).GetParent());
            StrikeOrder* const order = attack ? attack->FindStrikeOrder(*unit) : nullptr;

            if (order && order->state == STRIKE_ORDER_IN_PLACE && order->target->IsVisible() &&
                order->target->GetHits() > 0) {
                result = order->target.Get();
            }
        }
    }

    return result;
}

bool TaskAttack::HoldsFire(UnitInfo* unit) {
    TaskAttack* const attack = AiAttack_GetAttackTask(unit);
    StrikeOrder* const order = attack ? attack->FindStrikeOrder(*unit) : nullptr;

    return order && order->state != STRIKE_ORDER_IN_PLACE && attack->IsOrderOpen(*order);
}

bool TaskAttack::IsDestinationReached(UnitInfo* unit) {
    return unit->grid_x == unit->attack_site.x && unit->grid_y == unit->attack_site.y;
}

/* The leader stays as long as it is viable. A new one is the spotter, or a viable unit whose squared distance to the
 * target is less than twice that of the spotter. Without a spotter the viable unit nearest to the target leads, and
 * without a viable one the nearest of all.
 */
UnitInfo* TaskAttack::DetermineLeader() {
    UnitInfo* result;

    if (leader && IsViableLeader(&*leader)) {
        result = &*leader;

    } else {
        Point position;
        SmartPointer<UnitInfo> candidate(leader);
        int32_t distance;
        int32_t minimum_distance{INT32_MAX};

        attack_zone_reached = false;

        if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
            position = kill_unit_task->DeterminePosition();

        } else {
            position.x = 0;
            position.y = 0;
        }

        leader = recon_unit;
        leader_task = this;

        if (recon_unit) {
            minimum_distance = Access_GetSquaredDistance(&*recon_unit, position) * 2;
        }

        for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
            for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
                if (IsViableLeader(it2->Get())) {
                    distance = Access_GetSquaredDistance(it2->Get(), position);

                    if (!leader || distance < minimum_distance) {
                        leader = it2->Get();
                        leader_task = it->Get();
                        minimum_distance = distance;
                    }
                }
            }
        }

        if (!leader) {
            for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
                for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
                    distance = Access_GetSquaredDistance(it2->Get(), position);

                    if (!leader || distance < minimum_distance) {
                        leader = it2->Get();
                        leader_task = it->Get();
                        minimum_distance = distance;
                    }
                }
            }
        }

        if (candidate) {
            candidate->RemoveDelayedTask(this);
        }

        if (leader) {
            leader->AddDelayedTask(this);
        }

        result = &*leader;
    }

    return result;
}

/* The losses of the domains near the target that the team knows of, without the losses of the target's team.
 */
int32_t TaskAttack::GetKillZoneLoss(const SpottedUnit* target, uint32_t domains) {
    return AiPlayer_Teams[m_team].GetKillZones().GetLoss(target->GetLastPosition(), KillZoneRange, domains,
                                                         target->GetUnitTeam());
}

/* Whether the losses of every team near the target were more at sea than on land, at least a kill zone's loss.
 */
bool TaskAttack::IsInSeaKillZone(const SpottedUnit* target) {
    const KillZoneMap& kill_zones = AiPlayer_Teams[m_team].GetKillZones();
    const int32_t sea_loss = kill_zones.GetLoss(target->GetLastPosition(), KillZoneRange, MOBILE_SEA_UNIT);
    const int32_t land_loss = kill_zones.GetLoss(target->GetLastPosition(), KillZoneRange, MOBILE_LAND_UNIT);

    return sea_loss >= KillZoneMap::ZoneLoss && sea_loss > land_loss;
}

/* The unit domains of the attack. Where ships can reach the target, recruitable ships attack a target in a sea kill
 * zone first; otherwise the side whose recruitable units are worth more attacks, with land and sea units both counted
 * less their losses near the target. Recruitable ships join a land attack, and a naval attack whose recruitable ships
 * are worth one attack's share goes without air units.
 */
uint32_t TaskAttack::EvaluateUnitDomains() {
    SpottedUnit* target = nullptr;
    uint32_t result;

    AILOG(log, "Task Attack: Deciding if land attack is possible.");

    for (uint32_t i = 0; !target && i < primary_targets.GetCount(); ++i) {
        target = primary_targets[i].GetSpottedUnit();
    }

    if (target) {
        WeightTable weight_table;
        bool sea_unit_present = false;
        uint16_t task_priority = GetPriority();

        weight_table = AiPlayer_Teams[m_team].GetExtendedWeightTable(*target, 0x03);

        for (uint32_t i = 0; i < weight_table.GetCount(); ++i) {
            if (weight_table[i].weight > 0 &&
                !(ResourceManager_GetUnit(weight_table[i].unit_type).GetFlags() & MOBILE_LAND_UNIT) &&
                (ResourceManager_GetUnit(weight_table[i].unit_type).GetFlags() & MOBILE_SEA_UNIT)) {
                sea_unit_present = true;
            }
        }

        if (sea_unit_present) {
            auto world = ResourceManager_GetActiveWorld();
            AccessMap access_map(world);
            bool stationary_unit_present = false;
            Point position;
            Rect bounds;
            int32_t worth_of_land_units;
            int32_t worth_of_sea_units;

            rect_init(&bounds, 0, 0, 0, 0);

            for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
                for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
                    if (world->GetSurfaceType(x, y) == SURFACE_TYPE_LAND) {
                        access_map(x, y) = 2;
                    }
                }
            }

            for (auto it = UnitsManager_GroundCoverUnits.Begin(), it_end = UnitsManager_GroundCoverUnits.End();
                 it != it_end; ++it) {
                if ((*it).GetUnitType() == BRIDGE && (*it).IsVisibleToTeam(m_team)) {
                    access_map((*it).grid_x, (*it).grid_y) = 2;
                }
            }

            for (auto it = primary_targets.Begin(), it_end = primary_targets.End(); it != it_end; ++it) {
                SpottedUnit* spotted_unit = (*it).GetSpottedUnit();

                if (spotted_unit) {
                    position = spotted_unit->GetLastPosition();

                    if (access_map(position.x, position.y) == 2) {
                        SmartPointer<Continent> continent(new (std::nothrow)
                                                              Continent(access_map.GetMap(), 3, position, 0));
                        continent->GetBounds(bounds);
                    }
                }
            }

            worth_of_land_units = 0;
            worth_of_sea_units = 0;

            weight_table = AiPlayer_Teams[m_team].GetExtendedWeightTable(*target, 0x01);

            for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
                 it != it_end; ++it) {
                if ((*it).ammo > 0 && (*it).ammo >= (*it).GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) &&
                    !((*it).flags & MOBILE_AIR_UNIT) &&
                    (((*it).flags & MOBILE_SEA_UNIT) || access_map((*it).grid_x, (*it).grid_y) == 3) &&
                    Task_IsRecruitable(it->Get(), m_team, task_priority, this) &&
                    weight_table.GetWeight((*it).GetUnitType())) {
                    if ((*it).flags & MOBILE_SEA_UNIT) {
                        worth_of_sea_units += Ai_GetStrength(*it);

                    } else {
                        worth_of_land_units += Ai_GetStrength(*it);
                    }
                }
            }

            AILOG_LOG(log, "Land unit value: {}, sea unit value {}", worth_of_land_units, worth_of_sea_units);

            if (worth_of_sea_units > 0 || worth_of_land_units > 0) {
                bool is_land_attack;

                if (worth_of_sea_units > 0 && IsInSeaKillZone(target)) {
                    AILOG_LOG(log, "Naval attack first, the target lies in a sea kill zone.");

                    is_land_attack = false;

                } else {
                    int32_t land_value = worth_of_land_units;
                    int32_t sea_value = worth_of_sea_units;

                    if (land_value > 0 && sea_value > 0) {
                        const int32_t land_loss = GetKillZoneLoss(target, MOBILE_LAND_UNIT);
                        const int32_t sea_loss = GetKillZoneLoss(target, MOBILE_SEA_UNIT);

                        AILOG_LOG(log, "Lost near the target: land units {}, sea units {}", land_loss, sea_loss);

                        land_value -= land_loss;
                        sea_value -= sea_loss;
                    }

                    is_land_attack = land_value > sea_value;
                }

                if (is_land_attack) {
                    result = MOBILE_AIR_UNIT | MOBILE_LAND_UNIT;

                    if (worth_of_sea_units > 0) {
                        AILOG_LOG(log, "Ships join the land attack.");

                        result |= MOBILE_SEA_UNIT;
                    }

                } else if (worth_of_sea_units >= AiPlayer_Teams[m_team].GetAttackValueShare()) {
                    AILOG_LOG(log, "Naval attack without air units.");

                    result = MOBILE_SEA_UNIT;

                } else {
                    result = MOBILE_AIR_UNIT | MOBILE_SEA_UNIT;
                }

            } else {
                for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                     it != it_end; ++it) {
                    if ((*it).team == m_team && (*it).GetUnitType() == LANDPLT) {
                        stationary_unit_present = true;

                        if (access_map((*it).grid_x, (*it).grid_y) == 3) {
                            return MOBILE_AIR_UNIT | MOBILE_LAND_UNIT;
                        }
                    }
                }

                if (!stationary_unit_present) {
                    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                         it != it_end; ++it) {
                        if ((*it).team == m_team && access_map((*it).grid_x, (*it).grid_y) == 3) {
                            return MOBILE_AIR_UNIT | MOBILE_LAND_UNIT;
                        }
                    }
                }

                result = MOBILE_AIR_UNIT | MOBILE_SEA_UNIT;
            }

        } else {
            AILOG_LOG(log, "Must attack via land, targets are not near water");

            result = MOBILE_AIR_UNIT | MOBILE_LAND_UNIT;
        }

    } else {
        result = MOBILE_AIR_UNIT | MOBILE_LAND_UNIT;
    }

    return result;
}

/* Air units stay out of the attack while more air than surface units of the attack's domain were lost near the target,
 * at least a kill zone's loss.
 */
void TaskAttack::AvoidAirKillZone() {
    SpottedUnit* target = nullptr;

    for (uint32_t i = 0; !target && i < primary_targets.GetCount(); ++i) {
        target = primary_targets[i].GetSpottedUnit();
    }

    if (target && (access_flags & MOBILE_AIR_UNIT)) {
        const int32_t air_loss = GetKillZoneLoss(target, MOBILE_AIR_UNIT);

        if (air_loss >= KillZoneMap::ZoneLoss) {
            const int32_t surface_loss = GetKillZoneLoss(target, access_flags & (MOBILE_LAND_UNIT | MOBILE_SEA_UNIT));

            if (air_loss > surface_loss) {
                AILOG(log, "Task Attack: no air units, lost near the target: air units {}, surface units {}.", air_loss,
                      surface_loss);

                access_flags &= ~MOBILE_AIR_UNIT;
            }
        }
    }
}

void TaskAttack::Finish() {
    AILOG(log, "Task Attack: finish.");

    strike_orders.clear();
    member_waits.clear();

    if (support_attack_task) {
        support_attack_task->RemoveSelf();
        support_attack_task = nullptr;
    }

    // the leader would otherwise keep scheduling turn ends for the finished attack
    if (leader) {
        leader->RemoveDelayedTask(this);
        leader = nullptr;
    }

    if (recon_unit) {
        TaskManager.ClearUnitTasksAndRemindAvailable(&*recon_unit);
    }

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        (*it).GetSpottedUnit()->SetTask(nullptr);
        (*it).RemoveSelf();
    }

    primary_targets.Clear();
    secondary_targets.Clear();

    /* after a merge the kill task belongs to the attack that took the targets over */
    kill_unit_task = nullptr;

    TaskManager.RemoveTask(*this);
}

bool TaskAttack::RequestReconUnit(ResourceID unit_type, int32_t safe_distance) {
    bool result;

    if (UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], unit_type)->GetAttribute(ATTRIB_SCAN) >=
        safe_distance) {
        if (recon_unit) {
            if (recon_unit->GetUnitType() == unit_type) {
                return true;
            }

            TaskManager.ClearUnitTasksAndRemindAvailable(&*recon_unit);

            recon_unit = nullptr;
        }

        if (managed_unit_types->Find(&unit_type) >= 0) {
            result = true;

        } else {
            SmartPointer<TaskObtainUnits> obtain_units_task(new (std::nothrow)
                                                                TaskObtainUnits(this, DeterminePosition()));

            obtain_units_task->AddUnit(unit_type);

            managed_unit_types.PushBack(&unit_type);

            TaskManager.AppendTask(*obtain_units_task);

            result = true;
        }

    } else {
        result = false;
    }

    return result;
}

bool TaskAttack::FindReconUnit(ResourceID unit_type, int32_t safe_distance) {
    bool result;

    if (UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], unit_type)->GetAttribute(ATTRIB_SCAN) >=
        safe_distance) {
        SmartList<UnitInfo>* units{nullptr};
        UnitInfo* new_recon_unit{nullptr};
        uint16_t task_priority = GetPriority();

        if (ResourceManager_GetUnit(unit_type).GetFlags() & MOBILE_AIR_UNIT) {
            units = &UnitsManager_MobileAirUnits;

        } else {
            units = &UnitsManager_MobileLandSeaUnits;
        }

        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            // a damaged recon unit is not taken back from its repair task, Execute() would send it there again
            if ((*it).GetUnitType() == unit_type && (*it).GetBaseValues()->GetAttribute(ATTRIB_SCAN) >= safe_distance &&
                !Task_IsRepairDue(it->Get(), true) && Task_IsRecruitable(it->Get(), m_team, task_priority, this)) {
                if (!new_recon_unit || (new_recon_unit->GetTask() && !(*it).GetTask())) {
                    new_recon_unit = it->Get();
                }
            }
        }

        if (new_recon_unit) {
            if (recon_unit) {
                TaskManager.ClearUnitTasksAndRemindAvailable(&*recon_unit);
            }

            new_recon_unit->RemoveTasks();
            new_recon_unit->AddTask(this);
            recon_unit = new_recon_unit;

            recon_unit->attack_site.x = 0;
            recon_unit->attack_site.y = 0;

            result = true;

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

bool TaskAttack::IsReconUnitType(ResourceID unit_type) {
    return unit_type == AWAC || unit_type == SCOUT || unit_type == SCANNER || unit_type == FASTBOAT;
}

bool TaskAttack::IsReconUnitUsable(UnitInfo* unit) {
    bool result;

    if (IsReconUnitType(unit->GetUnitType()) && !Task_IsRepairDue(unit, true)) {
        int32_t safe_distance_ground;
        int32_t safe_distance_air;

        GetSafeDistances(&safe_distance_air, &safe_distance_ground);

        if (unit->GetUnitType() == AWAC) {
            result = unit->GetBaseValues()->GetAttribute(ATTRIB_SCAN) >= safe_distance_air;

        } else {
            result = unit->GetBaseValues()->GetAttribute(ATTRIB_SCAN) >= safe_distance_ground;
        }

    } else {
        result = false;
    }

    return result;
}

bool TaskAttack::IsWithinAttackRange(SpottedUnit* target, Point position) {
    bool result;

    if (target && target->GetAmmo() > 0) {
        int32_t distance = target->GetAttackRange() - 3;

        distance = distance * distance;

        result = Access_GetSquaredDistance(target->GetLastPosition(), position) <= distance;

    } else {
        result = false;
    }

    return result;
}

/* The damage that the current target and the defenders that cover it take.
 */
int32_t TaskAttack::GetRequiredDamage() {
    const Point position = kill_unit_task->GetSpottedUnit()->GetLastPosition();
    int32_t result = 0;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        if (it->Get() == &*kill_unit_task || IsWithinAttackRange((*it).GetSpottedUnit(), position)) {
            result += (*it).GetRequiredDamage();
        }
    }

    return result;
}

/* The sight that the group needs: enough members fire from within it to bring the damage that the attack requires, or
 * all of them while they are too few. None needs to see farther than the defenders fire.
 */
int32_t TaskAttack::GetNeededSight(int32_t safe_distance_air, int32_t safe_distance_ground) {
    std::vector<TaskKillUnit::UnitDamage> damages;
    int32_t needed_damage = 0;
    int32_t damage = 0;
    int32_t result = 0;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        (*it).GetUnitDamages(damages);
    }

    for (const TaskKillUnit::UnitDamage& unit_damage : damages) {
        needed_damage += unit_damage.damage;
    }

    needed_damage = std::min(needed_damage, GetRequiredDamage());

    while (damage < needed_damage) {
        ++result;
        damage = 0;

        for (const TaskKillUnit::UnitDamage& unit_damage : damages) {
            const int32_t safe_distance =
                (unit_damage.unit->flags & MOBILE_AIR_UNIT) ? safe_distance_air : safe_distance_ground;

            if (std::min<int32_t>(unit_damage.unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE), safe_distance) <=
                result) {
                damage += unit_damage.damage;
            }
        }
    }

    return result;
}

void TaskAttack::GetSafeDistances(int32_t* safe_distance_air, int32_t* safe_distance_ground) {
    *safe_distance_air = 0;
    *safe_distance_ground = 0;

    if (kill_unit_task) {
        const Point target_position = kill_unit_task->GetSpottedUnit()->GetLastPosition();
        int32_t safe_air_distance;
        int32_t safe_ground_distance;

        for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
            SpottedUnit* target = (*it).GetSpottedUnit();

            if (target) {
                UnitValues* unit_values = target->GetValues();

                if (unit_values->GetAttribute(ATTRIB_ATTACK) > 0) {
                    if (it->Get() == &*kill_unit_task || IsWithinAttackRange(target, target_position)) {
                        if (Access_IsValidAttackTargetType(target->GetUnitType(), AWAC)) {
                            *safe_distance_air =
                                std::max(*safe_distance_air, unit_values->GetAttribute(ATTRIB_RANGE) + 1);

                        } else {
                            *safe_distance_ground =
                                std::max(*safe_distance_ground, unit_values->GetAttribute(ATTRIB_RANGE) + 1);
                        }
                    }
                }
            }
        }

        safe_air_distance =
            *safe_distance_air -
            UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], AWAC)->GetAttribute(ATTRIB_SCAN);

        if (access_flags & MOBILE_LAND_UNIT) {
            safe_ground_distance =
                *safe_distance_ground -
                UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], SCANNER)->GetAttribute(ATTRIB_SCAN);

        } else {
            safe_ground_distance =
                *safe_distance_ground -
                UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], FASTBOAT)->GetAttribute(ATTRIB_SCAN);
        }

        if (safe_air_distance > 0 && safe_ground_distance > 0) {
            int32_t safe_distane = std::min(safe_air_distance, safe_ground_distance);

            *safe_distance_air -= safe_distane;
            *safe_distance_ground -= safe_distane;
        }
    }
}

void TaskAttack::UpdateReconUnit() {
    if (kill_unit_task) {
        int32_t safe_air_distance;
        int32_t safe_ground_distance;

        AILOG(log, "Task Attack: Update recon distances.");

        GetSafeDistances(&safe_air_distance, &safe_ground_distance);

        if (recon_unit) {
            if (recon_unit->GetUnitType() == AWAC) {
                if (recon_unit->GetBaseValues()->GetAttribute(ATTRIB_SCAN) >= safe_air_distance) {
                    return;
                }

            } else {
                if (recon_unit->GetBaseValues()->GetAttribute(ATTRIB_SCAN) >= safe_ground_distance) {
                    return;
                }
            }
        }

        AILOG_LOG(log, "Choose proper spotting unit.");

        if (access_flags & MOBILE_LAND_UNIT) {
            if (!FindReconUnit(SCOUT, safe_ground_distance) && !FindReconUnit(SCANNER, safe_ground_distance) &&
                !FindReconUnit(AWAC, safe_air_distance) && !RequestReconUnit(SCOUT, safe_ground_distance)) {
                RequestReconUnit(SCANNER, safe_ground_distance);
                RequestReconUnit(AWAC, safe_air_distance);
            }

        } else if (access_flags & MOBILE_SEA_UNIT) {
            if (!FindReconUnit(FASTBOAT, safe_ground_distance) && !FindReconUnit(AWAC, safe_air_distance)) {
                RequestReconUnit(FASTBOAT, safe_ground_distance);
                RequestReconUnit(AWAC, safe_air_distance);
            }

        } else {
            if (!FindReconUnit(AWAC, safe_air_distance)) {
                RequestReconUnit(AWAC, 0);
            }
        }
    }
}

/* The target nearest to the units of the attack on average. All that stay where they are come before those that move,
 * for which the distance grows by what they can move in their next turn. One put back in this turn comes after the
 * others of its kind.
 */
TaskKillUnit* TaskAttack::FindNearestTarget() const {
    TaskKillUnit* result = nullptr;
    int64_t minimum_distance = INT64_MAX;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        if ((*it).GetSpottedUnit()) {
            const Point position = (*it).GetSpottedUnit()->GetLastPosition();
            int64_t distance = (*it).IsPutBackThisTurn() ? INT32_MAX : 0;
            int32_t next_move = 0;

            if (TaskAttack_IsMobile(*it)) {
                distance += 2 * static_cast<int64_t>(INT32_MAX);
                next_move = 2 * (*it).GetSpottedUnit()->GetValues()->GetAttribute(ATTRIB_SPEED);
            }

            for (auto it2 = secondary_targets.Begin(); it2 != it_end; ++it2) {
                for (auto it3 = (*it2).GetUnits().Begin(), it3_end = (*it2).GetUnits().End(); it3 != it3_end; ++it3) {
                    distance +=
                        Access_GetApproximateDistance(Point((*it3).grid_x, (*it3).grid_y), position) + next_move;
                }
            }

            if (distance < minimum_distance) {
                result = it->Get();
                minimum_distance = distance;
            }
        }
    }

    return result;
}

/* The attack keeps its current target until that is gone, or until it puts it back as the leader found no way closer to
 * it in this turn. The next one is the nearest. One that moves is chosen anew once a turn only: a choice can move a
 * unit between the attack and its kill tasks, and that would change the next choice.
 */
void TaskAttack::ChooseFirstTarget() {
    AILOG(log, "Task Attack: Deciding which target to attack first.");

    if (secondary_targets.GetCount() > 0) {
        TaskKillUnit* target = kill_unit_task && kill_unit_task->GetSpottedUnit() ? kill_unit_task.Get() : nullptr;

        if (target && attack_zone_reached && leader && !target->IsPutBackThisTurn() && op_state < ATTACK_STATE_ATTACK &&
            leader->speed == leader->GetBaseValues()->GetAttribute(ATTRIB_SPEED)) {
            target->MarkPutBack();
            target = nullptr;
        }

        if (!target) {
            target = FindNearestTarget();

            if (kill_unit_task != target) {
                attack_zone_reached = false;
            }

            kill_unit_task = target;
        }
    }

    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
        AILOG_LOG(log, "Chose to attack {}",
                  ResourceManager_GetUnit(kill_unit_task->GetSpottedUnit()->GetUnitType()).GetSingularName().data());
    } else {
        AILOG_LOG(log, "No target chosen.");
    }
}

/* Takes over the targets of another attack and their units. The count toward giving up goes on, that of the attack with
 * more units.
 */
void TaskAttack::CopyTargets(TaskAttack* other) {
    if (other->CountUnits() > CountUnits()) {
        success_turn = other->success_turn;
    }

    for (auto it = other->primary_targets.Begin(), it_end = other->primary_targets.End(); it != it_end; ++it) {
        primary_targets.PushBack(*it);
    }

    for (auto it = other->secondary_targets.Begin(), it_end = other->secondary_targets.End(); it != it_end; ++it) {
        (*it).SetParent(this);
        (*it).GetSpottedUnit()->SetTask(this);
        secondary_targets.PushBack(*it);
    }
}

bool TaskAttack::IsTargetGroupInSight() {
    bool result;

    if (secondary_targets.GetCount() > 0) {
        uint16_t unit_team = GetCurrentTask()->GetSpottedUnit()->GetUnitTeam();

        for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
            for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
                if ((*it2).IsVisibleToTeam(unit_team)) {
                    return true;
                }
            }
        }

        result = false;

    } else {
        result = false;
    }

    return result;
}

bool TaskAttack::IsThereTimeToPrepare() {
    bool result;

    if (op_state <= ATTACK_STATE_GATHER_FORCES) {
        if (IsTargetGroupInSight()) {
            if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
                result = !kill_unit_task->GetSpottedUnit()->IsVisible();

            } else {
                result = false;
            }

        } else {
            result = true;
        }

    } else {
        result = false;
    }

    return result;
}

bool TaskAttack::MoveUnit(Task* task, UnitInfo* unit, Point site, int32_t caution_level) {
    Point target_position(unit->grid_x, unit->grid_y);
    Point position;
    auto info_map = AiPlayer_Teams[m_team].GetInfoMap();
    int16_t** damage_potential_map = AiPlayer_Teams[m_team].GetDamagePotentialMap(unit, caution_level);
    Rect bounds;
    ResourceID transporter = INVALID_ID;
    bool result;

    rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    if (Task_GetReadyUnitsCount(m_team, AIRTRANS) > 0) {
        transporter = AIRTRANS;

    } else if (Task_GetReadyUnitsCount(m_team, SEATRANS) > 0) {
        transporter = SEATRANS;

    } else if ((unit->GetUnitType() == COMMANDO || unit->GetUnitType() == INFANTRY) &&
               (Task_GetReadyUnitsCount(m_team, CLNTRANS) > 0)) {
        transporter = CLNTRANS;

    } else if (Task_GetReadyUnitsCount(m_team, AIRPLT) > 0) {
        transporter = AIRTRANS;

    } else if ((Task_GetReadyUnitsCount(m_team, SHIPYARD) > 0) || (unit == leader)) {
        transporter = SEATRANS;
    }

    AILOG(log, "Task Attack: Move {} at [{},{}] near [{},{}].",
          ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data(), target_position.x + 1,
          target_position.y + 1, site.x + 1, site.y + 1);

    TransporterMap map(unit, 0x01, caution_level, transporter);
    bool is_there_time_to_prepare = IsThereTimeToPrepare();

    if (damage_potential_map) {
        if (secondary_targets.GetCount() > 0) {
            if (!Task_RetreatFromDanger(this, unit, caution_level)) {
                if (GetCurrentTask()) {
                    uint16_t unit_team = GetCurrentTask()->GetSpottedUnit()->GetUnitTeam();
                    const ThreatModel* const model = AiPlayer_Teams[m_team].GetThreatModel();
                    const int32_t risk_level = ThreatModel::GetRiskLevel(unit);
                    int32_t minimum_distance;
                    int32_t unit_hits;
                    int32_t distance;

                    minimum_distance = Access_GetApproximateDistance(target_position, site) / 2;

                    unit_hits = unit->hits;

                    if (caution_level == CAUTION_LEVEL_AVOID_ALL_DAMAGE) {
                        unit_hits = 1;
                    }

                    for (int32_t i = 1; i < minimum_distance; ++i) {
                        position.x = site.x - i;
                        position.y = site.y + i;

                        for (int32_t direction = 0; direction < 8; direction += 2) {
                            for (int32_t range = 0; range < i * 2; ++range) {
                                position += DIRECTION_OFFSETS[direction];

                                if (Access_IsInsideBounds(&bounds, &position) &&
                                    damage_potential_map[position.x][position.y] < unit_hits &&
                                    (!is_there_time_to_prepare || !model ||
                                     !model->IsSeenByTeam(position, risk_level, unit_team))) {
                                    distance = (Access_GetApproximateDistance(position, site) / 2) +
                                               (Access_GetApproximateDistance(unit->grid_x - position.x,
                                                                              unit->grid_y - position.y) /
                                                4);

                                    if (distance < minimum_distance &&
                                        !(info_map[position.x][position.y] & INFO_MAP_CLEAR_OUT_ZONE) &&
                                        map.Search(position)) {
                                        if ((!(access_flags & MOBILE_LAND_UNIT) || !(unit->flags & MOBILE_LAND_UNIT) ||
                                             Access_GetModifiedSurfaceType(position.x, position.y) !=
                                                 SURFACE_TYPE_WATER) &&
                                            Access_IsAccessible(unit->GetUnitType(), m_team, position.x, position.y,
                                                                AccessModifier_SameClassBlocks)) {
                                            target_position = position;
                                            minimum_distance = distance;
                                        }
                                    }
                                }
                            }
                        }
                    }

                    unit->attack_site = target_position;

                    if (unit->grid_x == target_position.x && unit->grid_y == target_position.y) {
                        if (leader == unit) {
                            if (op_state == ATTACK_STATE_NORMAL_SEARCH) {
                                op_state = ATTACK_STATE_BOLD_SEARCH;

                                MoveUnits();

                            } else {
                                attack_zone_reached = true;

                                EvaluateAttackReadiness();
                                ChooseFirstTarget();
                            }
                        }

                        result = false;

                    } else {
                        if (unit->ammo > 0) {
                            caution_level = CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;
                        }

                        if (op_state < ATTACK_STATE_NORMAL_SEARCH && leader == unit) {
                            for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end;
                                 ++it) {
                                for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End();
                                     it2 != it2_end; ++it2) {
                                    (*it2).attack_site.x = 0;
                                    (*it2).attack_site.y = 0;
                                }
                            }
                        }

                        SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                            unit, task, 0, caution_level, target_position, &TaskTransport_MoveFinishedCallback));

                        move_task->SetFinishOnArrival(true);

                        TaskManager.AppendTask(*move_task);

                        result = true;
                    }

                } else {
                    result = false;
                }

            } else {
                result = true;
            }

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

Point TaskAttack::FindClosestDirectRoute(UnitInfo* unit, int32_t caution_level) {
    Point target_position(kill_unit_task->DeterminePosition());
    Point unit_position(unit->grid_x, unit->grid_y);
    Point best_site(unit_position);
    Point site;
    const World* world = ResourceManager_GetActiveWorld();
    AccessMap map(world);
    bool is_there_time_to_prepare = IsThereTimeToPrepare();
    int32_t surface_type;
    uint16_t unit_team = GetCurrentTask()->GetSpottedUnit()->GetUnitTeam();
    const ThreatModel* const model = AiPlayer_Teams[m_team].GetThreatModel();
    const int32_t risk_level = ThreatModel::GetRiskLevel(unit);
    Rect bounds;
    int32_t distance;
    int32_t minimum_distance;

    AILOG(log, "Find destination that does not require transport.");

    if (unit->flags & MOBILE_LAND_UNIT) {
        surface_type = SURFACE_TYPE_LAND;

    } else {
        surface_type = SURFACE_TYPE_WATER;
    }

    for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
        for (site.y = 0; site.y < ResourceManager_MapSize.y; ++site.y) {
            if (world->GetSurfaceType(site.x, site.y) == surface_type) {
                if (!is_there_time_to_prepare || !model || !model->IsSeenByTeam(site, risk_level, unit_team)) {
                    map(site.x, site.y) = 2;
                }
            }
        }
    }

    if ((unit->flags & MOBILE_LAND_UNIT) && (unit->flags & MOBILE_SEA_UNIT)) {
        for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
            for (site.y = 0; site.y < ResourceManager_MapSize.y; ++site.y) {
                if (world->GetSurfaceType(site.x, site.y) == SURFACE_TYPE_WATER) {
                    if (!is_there_time_to_prepare || !model || !model->IsSeenByTeam(site, risk_level, unit_team)) {
                        map(site.x, site.y) = 2;
                    }
                }
            }
        }
    }

    map.GetMap().ApplyCautionLevel(unit, caution_level);

    SmartPointer<Continent> continent(new (std::nothrow) Continent(map.GetMap(), 0x03, best_site, 0));

    rect_init(&bounds, 0, 0, 0, 0);

    continent->GetBounds(bounds);

    minimum_distance = Access_GetApproximateDistance(best_site, target_position) / 2;

    for (int32_t i = 1; i < minimum_distance; ++i) {
        site.x = target_position.x - i;
        site.y = target_position.y + i;

        for (int32_t direction = 0; direction < 8; direction += 2) {
            for (int32_t range = 0; range < i * 2; ++range) {
                site += DIRECTION_OFFSETS[direction];

                if (Access_IsInsideBounds(&bounds, &site) && map(site.x, site.y) == 3) {
                    distance = (Access_GetApproximateDistance(site, target_position) / 2) +
                               (Access_GetApproximateDistance(site, unit_position) / 6);

                    if (distance < minimum_distance &&
                        (!access_flags || Access_GetModifiedSurfaceType(site.x, site.y) != SURFACE_TYPE_WATER) &&
                        Access_IsAccessible(unit->GetUnitType(), m_team, site.x, site.y,
                                            AccessModifier_SameClassBlocks)) {
                        best_site = site;
                        minimum_distance = distance;
                    }
                }
            }
        }
    }

    AILOG_LOG(log, "Nearest location is [{},{}], distance {}.", best_site.x + 1, best_site.y + 1, minimum_distance);

    unit->attack_site = best_site;

    return best_site;
}

/* Moves the leader toward the attack's current target. The move is ordered for the task the leader belongs to, so the
 * leader keeps the rank of that task while it moves.
 */
bool TaskAttack::MoveReconUnit(int32_t caution_level) {
    Point position = kill_unit_task->DeterminePosition();
    Point site;
    bool is_visible_to_team = kill_unit_task->GetSpottedUnit()->IsVisible();
    bool result;

    AILOG(log, "Move recon unit.");

    if (op_state >= ATTACK_STATE_ADVANCE) {
        caution_level = CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;
    }

    if (!leader->ammo && !is_visible_to_team && op_state < ATTACK_STATE_BOLD_SEARCH) {
        caution_level = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
    }

    if (op_state == ATTACK_STATE_WAIT) {
        caution_level = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
    }

    if (!attack_zone_reached) {
        if ((leader->flags & MOBILE_AIR_UNIT) || op_state >= ATTACK_STATE_ADVANCE_USING_TRANSPORT ||
            op_state == ATTACK_STATE_WAIT) {
            result = MoveUnit(&*leader_task, &*leader, position, caution_level);

        } else {
            site = FindClosestDirectRoute(&*leader, caution_level);

            if (leader->grid_x == site.x && leader->grid_y == site.y) {
                attack_zone_reached = true;

                EvaluateAttackReadiness();
                ChooseFirstTarget();

                result = false;

            } else {
                if (op_state < ATTACK_STATE_NORMAL_SEARCH) {
                    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
                        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end;
                             ++it2) {
                            (*it2).attack_site.x = 0;
                            (*it2).attack_site.y = 0;
                        }
                    }
                }

                leader->attack_site = site;

                SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                    &*leader, &*leader_task, 0, caution_level, site, &TaskTransport_MoveFinishedCallback));

                move_task->SetFinishOnArrival(true);

                TaskManager.AppendTask(*move_task);

                result = true;
            }
        }

    } else {
        AILOG_LOG(log, "Previous destination was at leader's location.");

        result = false;
    }

    return result;
}

/* Whether the group goes on to the next stage: it has the damage that it needs, and its spotter stands on its site or
 * its members see their target by themselves.
 */
bool TaskAttack::IsAttackUnderControl() {
    int32_t projected_damage = 0;
    bool result;

    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
        for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
            projected_damage += (*it).GetTotalProjectedDamage();
        }

        if (projected_damage >= GetRequiredDamage()) {
            if (!kill_unit_task->GetSpottedUnit()->IsVisible()) {
                if (recon_unit && recon_unit->grid_x == recon_unit->attack_site.x &&
                    recon_unit->grid_y == recon_unit->attack_site.y) {
                    result = true;

                } else {
                    result = SeesItsTarget();
                }

            } else {
                result = true;
            }

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

bool TaskAttack::PlanMoveForReconUnit() {
    bool result;
    int32_t caution_level;

    AILOG(log, "Determine if moving recon unit is a good idea.");

    if (leader->speed > 0) {
        if (leader_task == leader->GetTask()) {
            if (leader->IsReadyForOrders(&*leader_task)) {
                caution_level = CAUTION_LEVEL_AVOID_ALL_DAMAGE;

                if (op_state >= ATTACK_STATE_ADVANCE) {
                    caution_level = CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;
                }

                if (!Task_RetreatFromDanger(this, &*leader, caution_level)) {
                    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
                        if (op_state > ATTACK_STATE_GATHER_FORCES && op_state < ATTACK_STATE_NORMAL_SEARCH) {
                            if ((leader->flags & MOBILE_LAND_UNIT) &&
                                Access_GetModifiedSurfaceType(leader->grid_x, leader->grid_y) != SURFACE_TYPE_LAND &&
                                AiPlayer_Teams[m_team].GetStrategy() != AI_STRATEGY_SCOUT_HORDE) {
                                result = MoveReconUnit(caution_level);

                            } else {
                                leader->attack_site.x = leader->grid_x;
                                leader->attack_site.y = leader->grid_y;

                                if (IsAttackUnderControl()) {
                                    result = MoveReconUnit(caution_level);

                                } else {
                                    AILOG_LOG(log, "Not enough units nearby group yet.");

                                    result = false;
                                }
                            }

                        } else {
                            result = MoveReconUnit(caution_level);
                        }

                    } else {
                        AILOG_LOG(log, "No target.");

                        result = false;
                    }

                } else {
                    AILOG_LOG(log, "Leader is retreating.");

                    result = true;
                }

            } else {
                AILOG_LOG(log, "Leader is not ready for orders");

                result = false;
            }

        } else {
            AILOG_LOG(log, "Leader is under control of another task.");

            result = false;
        }

    } else {
        AILOG_LOG(log, "Leader has no movement");

        result = false;
    }

    return result;
}

/* Ships do not lead an attack that takes land units, which could not follow them.
 */
bool TaskAttack::IsViableLeader(UnitInfo* unit) {
    bool result;

    if (unit->hits > 0 &&
        (!(access_flags & MOBILE_LAND_UNIT) || (unit->flags & (MOBILE_LAND_UNIT | MOBILE_AIR_UNIT)))) {
        if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
            if (kill_unit_task->GetSpottedUnit()->IsVisible()) {
                if (unit->GetUnitType() == COMMANDO || unit->GetUnitType() == SUBMARNE) {
                    int32_t unit_scan = unit->GetBaseValues()->GetAttribute(ATTRIB_SCAN);

                    result = Access_GetSquaredDistance(unit, kill_unit_task->GetSpottedUnit()->GetLastPosition()) <=
                             unit_scan * unit_scan;

                } else {
                    result = true;
                }

            } else if (recon_unit && recon_unit != unit) {
                result = false;

            } else {
                result = AiAttack_GetTargetValue(unit) <= unit->GetBaseValues()->GetAttribute(ATTRIB_SCAN);
            }

        } else {
            result = true;
        }

    } else {
        result = false;
    }

    return result;
}

Point TaskAttack::GetLeaderDestination() {
    Point result;

    if (leader->GetOrder() == ORDER_IDLE) {
        result = leader->attack_site;

    } else if (leader->speed > 0 && leader->path) {
        result = leader->path->GetPosition(&*leader);

    } else if (leader->speed > 0 && (leader->attack_site.x || leader->attack_site.y)) {
        result = leader->attack_site;

    } else {
        result.x = leader->grid_x;
        result.y = leader->grid_y;
    }

    return result;
}

void TaskAttack::FindNewSiteForUnit(UnitInfo* unit) {
    const World* world = ResourceManager_GetActiveWorld();
    AccessMap access_map(world);
    auto info_map = AiPlayer_Teams[m_team].GetInfoMap();
    int32_t caution_level =
        unit->ammo > 0 && DecidesAlone(*unit) ? CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE : CAUTION_LEVEL_AVOID_ALL_DAMAGE;

    access_map.GetMap().Init(unit, 0x01, caution_level);

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            if ((it2->Get()) != unit) {
                access_map((*it2).attack_site.x, (*it2).attack_site.y) = 0;
            }
        }
    }

    if (support_attack_task) {
        for (auto it = support_attack_task->GetUnits().Begin(), it_end = support_attack_task->GetUnits().End();
             it != it_end; ++it) {
            if ((it->Get()) != unit) {
                access_map((*it).attack_site.x, (*it).attack_site.y) = 0;
            }
        }
    }

    if (recon_unit && recon_unit != unit) {
        access_map(recon_unit->attack_site.x, recon_unit->attack_site.y) = 0;
    }

    Point position;
    Point destination = GetLeaderDestination();
    Point site(unit->grid_x, unit->grid_y);
    Point best_site(site);
    int32_t unit_angle = UnitsManager_GetTargetAngle(destination.x - site.x, destination.y - site.y);
    int32_t distance;
    int32_t minimum_distance = 50 * Access_GetApproximateDistance(destination, best_site);
    int32_t direction1;
    int32_t direction2;
    int32_t limit;

    for (int32_t i = 1; i < minimum_distance / 100; ++i) {
        direction1 = (unit_angle + 2) & 0x7;
        position.x = destination.x + DIRECTION_OFFSETS[direction1].x * i;
        position.y = destination.y + DIRECTION_OFFSETS[direction1].y * i;

        direction1 = (unit_angle + 3) & 0x6;
        direction2 = unit_angle & 0x01;

        for (; direction2 < 5; direction2 += 2) {
            switch (direction2) {
                case 0: {
                    limit = i;
                } break;

                case 1:
                case 2: {
                    limit = i * 2;
                } break;

                case 3: {
                    limit = i * 2 + 1;
                } break;

                default: {
                    limit = i + 1;
                } break;
            }

            for (int32_t j = 0; j < limit; ++j) {
                if (position.x >= 0 && position.x < ResourceManager_MapSize.x && position.y >= 0 &&
                    position.y < ResourceManager_MapSize.y && access_map(position.x, position.y) > 0 &&
                    (!info_map || !(info_map[position.x][position.y] & INFO_MAP_CLEAR_OUT_ZONE))) {
                    distance = 50 * Access_GetApproximateDistance(position, destination) +
                               Access_GetApproximateDistance(position, site);

                    if (distance < minimum_distance) {
                        minimum_distance = distance;
                        best_site = position;
                    }
                }

                position += DIRECTION_OFFSETS[direction1];
            }

            direction1 = (unit_angle + 2) & 0x7;
        }
    }

    unit->attack_site = best_site;
}

bool TaskAttack::MoveUnits() {
    bool result;

    if (DetermineLeader()) {
        Task_RemindMoveFinished(&*leader, true);
    }

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        if ((*it).MoveUnits()) {
            return true;
        }
    }

    if (support_attack_task) {
        result = support_attack_task->AddReminders();

    } else {
        result = false;
    }

    return result;
}

bool TaskAttack::IsAnyTargetInRange() {
    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            int32_t unit_range = (*it2).GetBaseValues()->GetAttribute(ATTRIB_RANGE);

            unit_range = unit_range * unit_range;

            for (auto it3 = secondary_targets.Begin(), it3_end = secondary_targets.End(); it3 != it3_end; ++it3) {
                if (Access_GetSquaredDistance(it2->Get(), (*it3).GetSpottedUnit()->GetLastPosition()) <= unit_range) {
                    return true;
                }
            }
        }
    }

    return false;
}

/* Whether one of the members sees as far as the group needs to, so that it can do without a spotter.
 */
bool TaskAttack::SeesItsTarget() {
    std::vector<UnitInfo*> members;
    int32_t safe_distance_air;
    int32_t safe_distance_ground;
    int32_t needed_sight;
    bool result = false;

    GetSafeDistances(&safe_distance_air, &safe_distance_ground);
    GetMembers(members);

    needed_sight = GetNeededSight(safe_distance_air, safe_distance_ground);

    for (UnitInfo* member : members) {
        const int32_t safe_distance = (member->flags & MOBILE_AIR_UNIT) ? safe_distance_air : safe_distance_ground;

        result = result || member->GetBaseValues()->GetAttribute(ATTRIB_SCAN) >= std::min(safe_distance, needed_sight);
    }

    return result;
}

void TaskAttack::EvaluateAttackReadiness() {
    int32_t required_damage = 0;
    int32_t projected_damage = 0;

    AILOG(log, "Considering readiness of attack.");

    if (op_state < ATTACK_STATE_WAIT) {
        op_state = ATTACK_STATE_WAIT;
    }

    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
        if (!kill_unit_task->GetSpottedUnit()->IsVisible() && !recon_unit && !SeesItsTarget()) {
            AILOG_LOG(log, "Task has no spotter.");

            op_state = ATTACK_STATE_WAIT;

            return;
        }

        required_damage = GetRequiredDamage();

        for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
            projected_damage += (*it).GetProjectedDamage();
        }
    }

    const bool has_target = kill_unit_task && kill_unit_task->GetSpottedUnit();

    // without a target there is nothing to be ready for
    if (has_target && projected_damage >= required_damage) {
        if (op_state == ATTACK_STATE_WAIT) {
            AILOG_LOG(log, "Enough units available.");

            op_state = ATTACK_STATE_GATHER_FORCES;
            attack_zone_reached = false;
        }

    } else if (has_target) {
        if (op_state > ATTACK_STATE_WAIT && (op_state < ATTACK_STATE_ATTACK || !IsAnyTargetInRange())) {
            AILOG_LOG(log, "Halt attack, too many losses.");

            op_state = ATTACK_STATE_WAIT;
        }
    }

    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
        if (op_state == ATTACK_STATE_NORMAL_SEARCH && !IsTargetGroupInSight()) {
            AILOG_LOG(log, "Reverting to Advance, all units hidden.");

            op_state = ATTACK_STATE_ADVANCE;
        }

        if (op_state >= ATTACK_STATE_GATHER_FORCES && op_state < ATTACK_STATE_NORMAL_SEARCH) {
            if (DetermineLeader() && attack_zone_reached && Task_IsReadyToTakeOrders(&*leader) && leader->speed > 0 &&
                IsAttackUnderControl()) {
                AILOG_LOG(log, "Ready for next stage of attack.");

                ++op_state;
                attack_zone_reached = false;

                MoveUnits();
            }

            Point position = kill_unit_task->GetSpottedUnit()->GetLastPosition();

            for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
                for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
                    int32_t unit_range = (*it2).GetAttackRange();

                    if (Access_GetSquaredDistance(it2->Get(), position) <= unit_range * unit_range) {
                        AILOG_LOG(log, "{} at [{},{}] is in assault range, shifting to attack mode.",
                                  ResourceManager_GetUnit((*it2).GetUnitType()).GetSingularName().data(),
                                  (*it2).grid_x + 1, (*it2).grid_y + 1);

                        if (op_state < ATTACK_STATE_NORMAL_SEARCH) {
                            ATTACK_CENSUS_COUNT_ASSAULT(m_team);
                        }

                        op_state = ATTACK_STATE_NORMAL_SEARCH;
                        attack_zone_reached = false;

                        MoveUnits();
                    }
                }
            }
        }

        if (op_state == ATTACK_STATE_NORMAL_SEARCH || op_state == ATTACK_STATE_BOLD_SEARCH) {
            if (kill_unit_task->GetSpottedUnit()->IsVisible()) {
                AILOG_LOG(log, "Target is visible.");

                op_state = ATTACK_STATE_ATTACK;
                attack_zone_reached = false;

                MoveUnits();
            }
        }

        if (op_state == ATTACK_STATE_ATTACK && !kill_unit_task->GetSpottedUnit()->IsVisible()) {
            AILOG_LOG(log, "Target not visible, changing from Attack to Search.");

            op_state = ATTACK_STATE_NORMAL_SEARCH;
            attack_zone_reached = false;

            MoveUnits();
        }

    } else {
        if (op_state > ATTACK_STATE_WAIT) {
            AILOG_LOG(log, "Target is destroyed, halting attack.");

            op_state = ATTACK_STATE_WAIT;
        }
    }
}

bool TaskAttack::IsDefenderDangerous(SpottedUnit* spotted_unit) {
    for (auto it = primary_targets.Begin(), it_end = primary_targets.End(); it != it_end; ++it) {
        if ((*it).GetSpottedUnit() && IsWithinAttackRange(spotted_unit, (*it).GetSpottedUnit()->GetLastPosition())) {
            return true;
        }
    }

    return false;
}

void TaskAttack::RemoveTask(TaskKillUnit* task) {
    primary_targets.Remove(*task);
    secondary_targets.Remove(*task);
    task->RemoveSelf();
}

// the kill task of a target the team no longer knows of ends, and the attack ends when it has none left
void TaskAttack::EventTargetLost(SpottedUnit& target) {
    SmartPointer<TaskKillUnit> lost_task;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end && !lost_task; ++it) {
        if ((*it).GetSpottedUnit() == &target) {
            lost_task = it->Get();
        }
    }

    for (auto it = primary_targets.Begin(), it_end = primary_targets.End(); it != it_end && !lost_task; ++it) {
        if ((*it).GetSpottedUnit() == &target) {
            lost_task = it->Get();
        }
    }

    target.SetTask(nullptr);

    for (StrikeOrder& order : strike_orders) {
        if (order.target == target) {
            order.state = STRIKE_ORDER_IN_PLACE;
        }
    }

    if (lost_task) {
        AILOG(log, "Task Attack: target {} lost.",
              ResourceManager_GetUnit(target.GetUnitType()).GetSingularName().data());

        KeepStrikers(*lost_task);
        RemoveTask(&*lost_task);
    }
}

/* Whether the current targets of the two attacks lie within the merge range.
 */
bool TaskAttack::IsNear(const TaskAttack& other) const {
    TaskKillUnit* const task = GetCurrentTask();
    TaskKillUnit* const other_task = other.GetCurrentTask();

    return !task || !other_task ||
           Access_GetSquaredDistance(task->GetSpottedUnit()->GetLastPosition(),
                                     other_task->GetSpottedUnit()->GetLastPosition()) <= MergeRange * MergeRange;
}

void TaskAttack::AssessEnemyUnits() {
    bool is_relevant;

    AILOG(log, "Assess which enemy units protect primary targets.");

    access_flags = unit_domains;

    AvoidAirKillZone();

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        (*it).GetSpottedUnit()->SetTask(nullptr);
    }

    m_base_priority = TASK_PRIORITY_ATTACK_DEFAULT;

    for (auto it = primary_targets.Begin(), it_end = primary_targets.End(); it != it_end; ++it) {
        SpottedUnit* const target = (*it).GetSpottedUnit();

        if (target) {
            is_relevant = false;

            if ((target->GetUnitFlags() & BUILDING) || target->GetUnitType() == CONSTRCT) {
                is_relevant = AiPlayer_Teams[m_team].IsEnemyTeam(target->GetUnitTeam());

                if (is_relevant && m_base_priority > TASK_PRIORITY_ATTACK_PRIORITY_TARGET &&
                    AiAttack_IsPriorityTarget(*target, m_team)) {
                    m_base_priority = TASK_PRIORITY_ATTACK_PRIORITY_TARGET;
                }

            } else {
                if (target->GetUnitTeam() == PLAYER_TEAM_ALIEN) {
                    is_relevant = true;

                } else if (AiAttack_IsWithinReach(*target, m_team)) {
                    is_relevant = true;

                    m_base_priority = TASK_PRIORITY_ATTACK_MOBILE;

                } else {
                    is_relevant = IsSwept(*target);
                }
            }

            if (is_relevant) {
                target->SetTask(this);

            } else {
                RemoveTask(it->Get());
            }
        }
    }

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        SpottedUnit* target = (*it).GetSpottedUnit();

        if (target->GetTask() == this || IsDefenderDangerous(target)) {
            target->SetTask(this);

        } else {
            RemoveTask(it->Get());
        }
    }

    for (auto it = AiPlayer_Teams[m_team].GetSpottedUnits().Begin(),
              it_end = AiPlayer_Teams[m_team].GetSpottedUnits().End();
         it != it_end; ++it) {
        if (AiPlayer_Teams[m_team].IsEnemyTeam((*it).GetUnitTeam()) && (*it).GetTask() != this &&
            IsDefenderDangerous(it->Get())) {
            TaskAttack* attack_task = dynamic_cast<TaskAttack*>((*it).GetTask());

            if (attack_task) {
                if (attack_task->GetAccessFlags() == access_flags &&
                    (attack_task->GetPriority() & TASK_PRIORITY_MASK) == m_base_priority && IsNear(*attack_task)) {
                    AILOG_LOG(log, "Merging attack tasks.");

                    attack_task->CopyTargets(this);

                    secondary_targets.Clear();

                    Finish();

                    return;
                }

            } else {
                SmartPointer<TaskKillUnit> task_kill_unit(new (std::nothrow)
                                                              TaskKillUnit(this, it->Get(), m_base_priority));

                (*it).SetTask(this);
                secondary_targets.PushBack(*task_kill_unit);

                TaskManager.AppendTask(*task_kill_unit);
            }
        }
    }

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        (*it).SetPriority(m_base_priority);
    }
}

bool TaskAttack::IsExecutionPhase() { return op_state >= ATTACK_STATE_ADVANCE; }

void TaskAttack::GetMembers(std::vector<UnitInfo*>& members) {
    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            members.push_back(it2->Get());
        }

        (*it).GetEscorts(members);
    }
}

int32_t TaskAttack::GetUnitValue() {
    std::vector<UnitInfo*> members;
    int32_t result = 0;

    GetMembers(members);

    for (UnitInfo* member : members) {
        result += Ai_GetStrength(*member);
    }

    return result;
}

int32_t TaskAttack::GetDefendersFire() {
    SpottedUnit* const target = kill_unit_task ? kill_unit_task->GetSpottedUnit() : nullptr;

    if (!target) {
        return 0;
    }

    if (target != fire_target || fire_turn != GameManager_TurnCounter) {
        const Point position = target->GetLastPosition();

        fire_target = target;
        fire_turn = GameManager_TurnCounter;
        defenders_fire = 0;

        // the armed enemies covering the target fire at the attackers on their way in, each counts once
        for (auto it = AiPlayer_Teams[m_team].GetSpottedUnits().Begin(),
                  it_end = AiPlayer_Teams[m_team].GetSpottedUnits().End();
             it != it_end; ++it) {
            if (it->Get() != target && (*it).GetHits() > 0 && (*it).GetAmmo() > 0 &&
                AiPlayer_Teams[m_team].IsEnemyTeam((*it).GetUnitTeam())) {
                const int32_t range = (*it).GetAttackRange();

                if (range > 0 && Access_GetSquaredDistance((*it).GetLastPosition(), position) <= range * range) {
                    defenders_fire +=
                        (*it).GetValues()->GetAttribute(ATTRIB_ATTACK) * (*it).GetValues()->GetAttribute(ATTRIB_ROUNDS);
                }
            }
        }
    }

    return defenders_fire;
}

bool TaskAttack::IsCurrentTarget(const TaskKillUnit* task) const { return kill_unit_task.Get() == task; }

/* The kill task of the current target, or the first one before the attack chose. It takes the reserve's finishers.
 */
TaskKillUnit* TaskAttack::GetCurrentTask() const {
    TaskKillUnit* result = nullptr;

    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
        result = kill_unit_task.Get();

    } else if (secondary_targets.GetCount() > 0 && secondary_targets[0].GetSpottedUnit()) {
        result = &secondary_targets[0];
    }

    return result;
}
