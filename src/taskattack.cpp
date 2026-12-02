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

#include <format>

#include "access.hpp"
#include "accessmap.hpp"
#include "aiattack.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "attack_census.hpp"
#include "continent.hpp"
#include "game_manager.hpp"
#include "randomizer.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "task_manager.hpp"
#include "taskrepair.hpp"
#include "tasktransport.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "world.hpp"

static inline uint32_t GetHeatMapValue(UnitInfo* unit, HeatMap* heat_map, int32_t x, int32_t y) {
    if (!heat_map) {
        return 0;
    }

    if (unit->GetUnitType() == COMMANDO) {
        return heat_map->GetStealthLand(x, y);

    } else if (UnitsManager_IsUnitUnderWater(unit)) {
        return heat_map->GetStealthSea(x, y);

    } else {
        return heat_map->GetComplete(x, y);
    }
}

TaskAttack::TaskAttack(SpottedUnit* spotted_unit, uint16_t task_priority)
    : Task(spotted_unit->GetTeam(), nullptr, task_priority) {
    op_state = ATTACK_STATE_INIT;
    attack_zone_reached = false;
    target_team = spotted_unit->GetUnitTeam();
    access_flags = 0;

    TaskKillUnit* task = new (std::nothrow) TaskKillUnit(this, spotted_unit, task_priority);

    primary_targets.PushBack(*task);
    secondary_targets.PushBack(*task);
}

TaskAttack::~TaskAttack() {}

bool TaskAttack::IsUnitUsable(UnitInfo& unit) { return !recon_unit && IsReconUnitUsable(&unit); }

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
    uint16_t result;

    if (secondary_targets.GetCount()) {
        result = secondary_targets[0].GetPriority();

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
            unit_value += (*it2).GetNormalRateBuildCost();
        }

        (*it).GetEscorts(escorts);
        projected_damage += (*it).GetProjectedDamage();
        required_damage += (*it).GetRequiredDamage();
    }

    for (UnitInfo* escort : escorts) {
        escort_value += escort->GetNormalRateBuildCost();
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

void TaskAttack::BeginTurn() {
    if (op_state == ATTACK_STATE_INIT || !Randomizer_Generate(21)) {
        if (EvaluateLandAttack()) {
            access_flags = MOBILE_AIR_UNIT | MOBILE_LAND_UNIT;

        } else {
            access_flags = MOBILE_AIR_UNIT | MOBILE_SEA_UNIT;
        }
    }

    AssessEnemyUnits();

    attack_zone_reached = false;

    if (secondary_targets.GetCount()) {
        ChooseFirstTarget();
        UpdateReconUnit();
        EvaluateAttackReadiness();

        if (!support_attack_task && secondary_targets.GetCount() > 5) {
            support_attack_task = new (std::nothrow) TaskSupportAttack(this);

            TaskManager.AppendTask(*support_attack_task);
        }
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

void TaskAttack::HandOverUnit(UnitInfo& unit, TaskKillUnit& task) {
    AILOG(log, "{} at [{},{}] takes on {} at [{},{}].",
          ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data(), unit.grid_x + 1, unit.grid_y + 1,
          ResourceManager_GetUnit(task.GetSpottedUnit()->GetUnitType()).GetSingularName().data(),
          task.GetSpottedUnit()->GetLastPositionX() + 1, task.GetSpottedUnit()->GetLastPositionY() + 1);

    TaskManager.ClearUnitTasksAndRemindAvailable(&unit);
    task.AddUnit(unit);
    Task_RemindMoveFinished(&unit, true);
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

bool TaskAttack::MoveCombatUnit(Task* task, UnitInfo* unit) {
    int32_t caution_level;
    bool result;

    AILOG(log, "Task Attack: move combat unit.");

    if (op_state > ATTACK_STATE_GATHER_FORCES) {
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

                    if (projected_damage < unit->hits) {
                        SmartPointer<TaskMove> move_task(
                            new (std::nothrow) TaskMove(unit, task, 0, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, site,
                                                        &TaskTransport_MoveFinishedCallback));

                        TaskManager.AppendTask(*move_task);

                        return true;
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

bool TaskAttack::IsDestinationReached(UnitInfo* unit) {
    return unit->grid_x == unit->attack_site.x && unit->grid_y == unit->attack_site.y;
}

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
            minimum_distance = Access_GetSquaredDistance(&*recon_unit, position);
        }

        for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
            for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
                if (IsViableLeader(it2->Get())) {
                    distance = Access_GetSquaredDistance(it2->Get(), position);

                    if (!recon_unit || distance < minimum_distance) {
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

bool TaskAttack::EvaluateLandAttack() {
    SpottedUnit* target = nullptr;
    bool result;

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
                    Task_IsRecruitable(it->Get(), m_team, task_priority) &&
                    weight_table.GetWeight((*it).GetUnitType())) {
                    if ((*it).flags & MOBILE_SEA_UNIT) {
                        worth_of_sea_units += (*it).GetBaseValues()->GetAttribute(ATTRIB_TURNS);

                    } else {
                        worth_of_land_units += (*it).GetBaseValues()->GetAttribute(ATTRIB_TURNS);
                    }
                }
            }

            AILOG_LOG(log, "Land unit value: {}, sea unit value {}", worth_of_land_units, worth_of_sea_units);

            if (worth_of_sea_units > 0 || worth_of_land_units > 0) {
                result = worth_of_land_units > worth_of_sea_units;

            } else {
                for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                     it != it_end; ++it) {
                    if ((*it).team == m_team && (*it).GetUnitType() == LANDPLT) {
                        stationary_unit_present = true;

                        if (access_map((*it).grid_x, (*it).grid_y) == 3) {
                            return true;
                        }
                    }
                }

                if (!stationary_unit_present) {
                    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                         it != it_end; ++it) {
                        if ((*it).team == m_team && access_map((*it).grid_x, (*it).grid_y) == 3) {
                            return true;
                        }
                    }
                }

                result = false;
            }

        } else {
            AILOG_LOG(log, "Must attack via land, targets are not near water");

            result = true;
        }

    } else {
        result = true;
    }

    return result;
}

void TaskAttack::Finish() {
    AILOG(log, "Task Attack: finish.");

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
                !Task_IsRepairDue(it->Get(), true) && Task_IsRecruitable(it->Get(), m_team, task_priority)) {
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

bool TaskAttack::IsReconUnitUsable(UnitInfo* unit) {
    bool result;

    if ((unit->GetUnitType() == AWAC || unit->GetUnitType() == SCOUT || unit->GetUnitType() == SCANNER ||
         unit->GetUnitType() == FASTBOAT) &&
        !Task_IsRepairDue(unit, true)) {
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

        if (access_flags & MOBILE_SEA_UNIT) {
            if (!FindReconUnit(FASTBOAT, safe_ground_distance) && !FindReconUnit(AWAC, safe_air_distance)) {
                RequestReconUnit(FASTBOAT, safe_ground_distance);
                RequestReconUnit(AWAC, safe_air_distance);
            }

        } else if (access_flags & MOBILE_LAND_UNIT) {
            if (!FindReconUnit(SCOUT, safe_ground_distance) && !FindReconUnit(SCANNER, safe_ground_distance) &&
                !FindReconUnit(AWAC, safe_air_distance) && !RequestReconUnit(SCOUT, safe_ground_distance)) {
                RequestReconUnit(SCANNER, safe_ground_distance);
                RequestReconUnit(AWAC, safe_air_distance);
            }

        } else {
            if (!FindReconUnit(AWAC, safe_air_distance)) {
                RequestReconUnit(AWAC, 0);
            }
        }
    }
}

void TaskAttack::ChooseFirstTarget() {
    AILOG(log, "Task Attack: Deciding which target to attack first.");

    if (secondary_targets.GetCount() > 0) {
        kill_unit_task = secondary_targets[0];

        if (attack_zone_reached && leader && !kill_unit_task->IsPutBackThisTurn()) {
            if (leader->speed == leader->GetBaseValues()->GetAttribute(ATTRIB_SPEED)) {
                TaskKillUnit* task = &*kill_unit_task;
                task->MarkPutBack();
                secondary_targets.Remove(*kill_unit_task);
                secondary_targets.PushBack(*kill_unit_task);
                kill_unit_task = secondary_targets[0];

                if (kill_unit_task != task) {
                    attack_zone_reached = false;
                }
            }
        }
    }

    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
        AILOG_LOG(log, "Chose to attack {}",
                  ResourceManager_GetUnit(kill_unit_task->GetSpottedUnit()->GetUnitType()).GetSingularName().data());
    } else {
        AILOG_LOG(log, "No target chosen.");
    }
}

void TaskAttack::CopyTargets(TaskAttack* other) {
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
        uint16_t unit_team = secondary_targets[0].GetSpottedUnit()->GetUnitTeam();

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
                if (secondary_targets[0].GetSpottedUnit()) {
                    uint16_t unit_team = secondary_targets[0].GetSpottedUnit()->GetUnitTeam();
                    HeatMap* heat_map = UnitsManager_TeamInfo[unit_team].heat_map.get();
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
                                    (!is_there_time_to_prepare ||
                                     GetHeatMapValue(unit, heat_map, position.x, position.y) == 0)) {
                                    distance = (Access_GetApproximateDistance(position, site) / 2) +
                                               (Access_GetApproximateDistance(unit->grid_x - position.x,
                                                                              unit->grid_y - position.y) /
                                                4);

                                    if (distance < minimum_distance &&
                                        !(info_map[position.x][position.y] & INFO_MAP_CLEAR_OUT_ZONE) &&
                                        map.Search(position)) {
                                        if ((!(access_flags & MOBILE_LAND_UNIT) ||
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
    uint16_t unit_team = secondary_targets[0].GetSpottedUnit()->GetUnitTeam();
    HeatMap* heat_map = UnitsManager_TeamInfo[unit_team].heat_map.get();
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
                if (!is_there_time_to_prepare || GetHeatMapValue(unit, heat_map, site.x, site.y) == 0) {
                    map(site.x, site.y) = 2;
                }
            }
        }
    }

    if ((unit->flags & MOBILE_LAND_UNIT) && (unit->flags & MOBILE_SEA_UNIT)) {
        for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
            for (site.y = 0; site.y < ResourceManager_MapSize.y; ++site.y) {
                if (world->GetSurfaceType(site.x, site.y) == SURFACE_TYPE_WATER) {
                    if (!is_there_time_to_prepare || GetHeatMapValue(unit, heat_map, site.x, site.y) == 0) {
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
            result = MoveUnit(this, &*leader, position, caution_level);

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

                SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(&*leader, this, 0, caution_level, site,
                                                                             &TaskTransport_MoveFinishedCallback));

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

bool TaskAttack::IsAttackUnderControl() {
    int32_t projected_damage = 0;
    int32_t required_damage = 0;
    Point unit_location;
    bool result;

    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
        unit_location = kill_unit_task->GetSpottedUnit()->GetLastPosition();

        for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
            if ((it->Get()) == &*kill_unit_task || IsWithinAttackRange((*it).GetSpottedUnit(), unit_location)) {
                required_damage += (*it).GetRequiredDamage();
            }

            projected_damage += (*it).GetTotalProjectedDamage();
        }

        if (projected_damage >= required_damage) {
            if (!kill_unit_task->GetSpottedUnit()->IsVisible()) {
                if (recon_unit && recon_unit->grid_x == recon_unit->attack_site.x &&
                    recon_unit->grid_y == recon_unit->attack_site.y) {
                    result = true;

                } else {
                    int32_t max_unit_worth = 0;
                    int32_t max_unit_scan = 0;
                    int32_t unit_worth;
                    int32_t unit_scan;

                    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
                        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end;
                             ++it2) {
                            unit_worth = AiAttack_GetTargetValue(it2->Get());
                            unit_scan = (*it2).GetBaseValues()->GetAttribute(ATTRIB_SCAN);
                            max_unit_worth = std::max(max_unit_worth, unit_worth);
                            max_unit_scan = std::max(max_unit_scan, unit_scan);
                        }
                    }

                    result = max_unit_worth <= max_unit_scan;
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

bool TaskAttack::IsViableLeader(UnitInfo* unit) {
    bool result;

    if (unit->hits > 0) {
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
    int32_t caution_level = unit->ammo > 0 ? CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE : CAUTION_LEVEL_AVOID_ALL_DAMAGE;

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

bool TaskAttack::IsReconUnitAvailable() {
    bool result;

    if (recon_unit) {
        result = true;

    } else {
        int32_t safe_distance_air = 0;
        int32_t safe_distance_ground = 0;
        UnitValues* unit_values;

        GetSafeDistances(&safe_distance_air, &safe_distance_ground);

        for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
            for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
                unit_values = (*it2).GetBaseValues();

                if ((*it2).flags & MOBILE_AIR_UNIT) {
                    if (unit_values->GetAttribute(ATTRIB_SCAN) >= safe_distance_air) {
                        return true;
                    }

                } else {
                    if (unit_values->GetAttribute(ATTRIB_SCAN) >= safe_distance_ground) {
                        return true;
                    }
                }
            }
        }

        result = false;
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
        if (!kill_unit_task->GetSpottedUnit()->IsVisible() && !IsReconUnitAvailable()) {
            AILOG_LOG(log, "Task has no spotter.");

            op_state = ATTACK_STATE_WAIT;

            return;
        }

        const Point target_position = kill_unit_task->GetSpottedUnit()->GetLastPosition();

        for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
            if ((it->Get()) == &*kill_unit_task || IsWithinAttackRange((*it).GetSpottedUnit(), target_position)) {
                required_damage += (*it).GetRequiredDamage();
            }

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

// the kill task of a target the team no longer knows of ends and gives back its units; the attack ends with its last
// target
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

    if (lost_task) {
        AILOG(log, "Task Attack: target {} lost.",
              ResourceManager_GetUnit(target.GetUnitType()).GetSingularName().data());

        RemoveTask(&*lost_task);
    }
}

void TaskAttack::AssessEnemyUnits() {
    bool is_relevant;

    AILOG(log, "Assess which enemy units protect primary targets.");

    access_flags |= MOBILE_AIR_UNIT;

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
                    (attack_task->GetPriority() & TASK_PRIORITY_MASK) == m_base_priority) {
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

int32_t TaskAttack::GetUnitValue() {
    std::vector<UnitInfo*> escorts;
    int32_t result = 0;

    for (auto it = secondary_targets.Begin(), it_end = secondary_targets.End(); it != it_end; ++it) {
        for (auto it2 = (*it).GetUnits().Begin(), it2_end = (*it).GetUnits().End(); it2 != it2_end; ++it2) {
            result += (*it2).GetNormalRateBuildCost();
        }

        (*it).GetEscorts(escorts);
    }

    for (UnitInfo* escort : escorts) {
        result += escort->GetNormalRateBuildCost();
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

/* The kill task that takes the reserve's finishers: the one the attack works on, or its first one before it chose.
 */
TaskKillUnit* TaskAttack::GetFinisherTask() const {
    TaskKillUnit* result = nullptr;

    if (kill_unit_task && kill_unit_task->GetSpottedUnit()) {
        result = kill_unit_task.Get();

    } else if (secondary_targets.GetCount() > 0 && secondary_targets[0].GetSpottedUnit()) {
        result = &secondary_targets[0];
    }

    return result;
}
