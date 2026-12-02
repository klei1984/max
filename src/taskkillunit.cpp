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

#include "taskkillunit.hpp"

#include <format>

#include "access.hpp"
#include "aiattack.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "task_manager.hpp"
#include "taskattack.hpp"
#include "taskescort.hpp"
#include "taskmove.hpp"
#include "taskrepair.hpp"
#include "taskwaittoattack.hpp"
#include "ticktimer.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

TaskKillUnit::TaskKillUnit(TaskAttack* task_attack, SpottedUnit* spotted_unit_, uint16_t priority_)
    : Task(spotted_unit_->GetTeam(), task_attack, priority_) {
    spotted_unit = spotted_unit_;
    unit_requests = 0;
    seek_target = true;
    hits = spotted_unit_->GetHits();

    if (spotted_unit_->GetValues()->GetAttribute(ATTRIB_AMMO) > 0 &&
        spotted_unit_->GetUnitTeam() != PLAYER_TEAM_ALIEN) {
        required_damage = hits;
        hits *= 2;

    } else {
        required_damage = 1;
    }
}

TaskKillUnit::~TaskKillUnit() {}

void TaskKillUnit::HoldRecruitsThisTurn() { recruit_turn = GameManager_TurnCounter + 1; }

// the attack put the target behind its other targets in this turn
bool TaskKillUnit::IsPutBackThisTurn() const { return put_back_turn == GameManager_TurnCounter; }

void TaskKillUnit::MarkPutBack() { put_back_turn = GameManager_TurnCounter; }

int32_t TaskKillUnit::GetProjectedDamage(UnitInfo* attacker, const SpottedUnit& target) {
    UnitValues* const target_values = target.GetValues();
    int32_t damage_potential =
        AiAttack_GetAttackPotential(attacker, target) * attacker->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS);

    if (target_values->GetAttribute(ATTRIB_ATTACK) > 0) {
        if ((target_values->GetAttribute(ATTRIB_SPEED) == 0 &&
             attacker->GetBaseValues()->GetAttribute(ATTRIB_RANGE) > target_values->GetAttribute(ATTRIB_RANGE)) ||
            !Access_IsValidAttackTargetType(target.GetUnitType(), attacker->GetUnitType())) {
            damage_potential += target.GetHits() - 1;
        }
    }

    return damage_potential;
}

void TaskKillUnit::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    TaskKillUnit* unit_kill_task = dynamic_cast<TaskKillUnit*>(task);

    if (result == TASKMOVE_RESULT_BLOCKED) {
        // The unit cannot reach the target. Re-ordering it here would pick the same attack
        // site and issue an identical path request, which fails the same way.
        AILOG(log, "Kill unit: {} cannot reach the target, not re-ordering it this turn.",
              ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data());

    } else if (result != TASKMOVE_RESULT_SUCCESS || !AiAttack_EvaluateAssault(unit, task, &MoveFinishedCallback)) {
        unit_kill_task->GiveOrdersToUnit(unit);
    }
}

void TaskKillUnit::FindVaildTypes() {
    TaskAttack* attack_task = dynamic_cast<TaskAttack*>(&*m_parent);
    uint32_t unit_flags = 0;
    uint32_t unit_flags2 = attack_task->GetAccessFlags();

    if (spotted_unit) {
        AILOG(log, "Kill unit: Find Valid Types");

        weight_table = AiPlayer_Teams[m_team].GetExtendedWeightTable(*spotted_unit, 0x01);

        for (uint32_t i = 0; i < weight_table.GetCount(); ++i) {
            if (weight_table[i].weight > 0) {
                if (weight_table[i].unit_type == SCOUT &&
                    AiPlayer_Teams[m_team].GetStrategy() != AI_STRATEGY_SCOUT_HORDE) {
                    unit_flags |= MOBILE_LAND_UNIT;

                } else {
                    unit_flags |= ResourceManager_GetUnit(weight_table[i].unit_type).GetFlags() &
                                  (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT);
                }
            }
        }

        if (spotted_unit->GetUnitFlags() & MOBILE_AIR_UNIT) {
            unit_flags2 |= MOBILE_AIR_UNIT;
        }

        if (unit_flags & unit_flags2) {
            unit_flags &= unit_flags2;

            if (unit_flags & MOBILE_LAND_UNIT) {
                AILOG_LOG(log, "Selecting land units.");
            }

            if (unit_flags & MOBILE_AIR_UNIT) {
                AILOG_LOG(log, "Selecting air units.");
            }

            if (unit_flags & MOBILE_SEA_UNIT) {
                AILOG_LOG(log, "Selecting sea units.");
            }

        } else if (unit_flags & MOBILE_AIR_UNIT) {
            unit_flags = MOBILE_AIR_UNIT;

            AILOG_LOG(log, "Forcing valid type to air units.");

        } else {
            unit_flags = 0;

            AILOG_LOG(log, "No valid types available");
        }

        for (uint32_t i = 0; i < weight_table.GetCount(); ++i) {
            if (weight_table[i].weight > 0) {
                if (weight_table[i].unit_type != COMMANDO) {
                    if (unit_flags & ResourceManager_GetUnit(weight_table[i].unit_type).GetFlags()) {
                        if (weight_table[i].unit_type == SCOUT && !(unit_flags & MOBILE_LAND_UNIT) &&
                            AiPlayer_Teams[m_team].GetStrategy() != AI_STRATEGY_SCOUT_HORDE) {
                            weight_table[i].weight = 0;
                        }

                    } else {
                        weight_table[i].weight = 0;
                    }
                }
            }
        }
    }
}

bool TaskKillUnit::GetNewUnits() {
    TransporterMap* map;
    bool is_found = false;
    bool result;

    if (spotted_unit) {
        AILOG(log, "Kill {}: Get new units ",
              ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data());

        if (!weight_table.GetCount()) {
            FindVaildTypes();

            is_found = true;
        }

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            if (!weight_table.GetWeight((*it).GetUnitType())) {
                TaskManager.ClearUnitTasksAndRemindAvailable(it->Get());
            }
        }

        if (hits > GetProjectedDamage() && GameManager_TurnCounter >= recruit_turn && IsAttackShareLeft()) {
            if (seek_target) {
                SmartPointer<UnitInfo> unit1;
                SmartPointer<UnitInfo> unit2;
                int32_t distance;

                if (!is_found) {
                    FindVaildTypes();
                    is_found = true;
                }

                if (m_parent) {
                    unit2 = dynamic_cast<TaskAttack*>(&*m_parent)->DetermineLeader();

                } else {
                    unit2 = nullptr;
                }

                if (unit2 && !(unit2->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT)) &&
                    unit2->GetUnitType() != COMMANDO) {
                    ResourceID unit_type = INVALID_ID;

                    if (Task_GetReadyUnitsCount(m_team, AIRTRANS) > 0) {
                        unit_type = AIRTRANS;

                    } else if (Task_GetReadyUnitsCount(m_team, SEATRANS) > 0) {
                        unit_type = SEATRANS;
                    }

                    map = new (std::nothrow)
                        TransporterMap(&*unit2, 0x01, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, unit_type);

                } else {
                    map = nullptr;
                }

                do {
                    unit1 = FindClosestCombatUnit(&UnitsManager_MobileLandSeaUnits, nullptr, &distance, map);
                    unit1 = FindClosestCombatUnit(&UnitsManager_MobileAirUnits, &*unit1, &distance, nullptr);

                    if (unit1) {
                        unit1->RemoveTasks();
                        AddUnit(*unit1);

                        if (TickTimer_HaveTimeToThink()) {
                            if (!unit2 && m_parent) {
                                unit2 = dynamic_cast<TaskAttack*>(&*m_parent)->DetermineLeader();
                            }

                        } else {
                            AILOG_LOG(log, "Get new units halted, {} msecs since frame update",
                                      TickTimer_GetElapsedTime());

                            if (!IsScheduledForTurnStart()) {
                                TaskManager.AppendReminder(new (std::nothrow) class RemindTurnStart(*this));
                            }

                            delete map;

                            return true;
                        }
                    }

                } while (unit1 && hits > GetProjectedDamage() && IsAttackShareLeft());

                delete map;

                seek_target = false;
            }

            if (hits > GetProjectedDamage() && IsAttackShareLeft()) {
                if (!unit_requests) {
                    if (!is_found) {
                        FindVaildTypes();

                        is_found = true;
                    }

                    SmartPointer<TaskObtainUnits> obtain_units_task;
                    SmartPointer<UnitInfo> unit;
                    WeightTable table(weight_table);
                    int32_t turns_till_mission_end = Task_EstimateTurnsTillMissionEnd();
                    int32_t remaining_hits;
                    ResourceID unit_type;

                    for (uint32_t i = 0; i < table.GetCount(); ++i) {
                        if (table[i].unit_type != INVALID_ID) {
                            if (UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], table[i].unit_type)
                                        ->GetAttribute(ATTRIB_TURNS) > turns_till_mission_end ||
                                (ResourceManager_GetUnit(table[i].unit_type).GetFlags() & REGENERATING_UNIT)) {
                                table[i].weight = 0;
                            }
                        }
                    }

                    remaining_hits = hits - GetProjectedDamage();

                    do {
                        unit_type = table.RollUnitType();

                        if (unit_type != INVALID_ID) {
                            AILOG_LOG(log, "adding {}", ResourceManager_GetUnit(unit_type).GetSingularName().data());

                            unit = new (std::nothrow) UnitInfo(unit_type, m_team, UnitInfo::NO_ID);

                            remaining_hits -= GetProjectedDamage(&*unit, *spotted_unit);

                            obtain_units_task =
                                new (std::nothrow) TaskObtainUnits(this, spotted_unit->GetLastPosition());

                            ++unit_requests;

                            obtain_units_task->AddUnit(unit_type);

                            TaskManager.AppendTask(*obtain_units_task);

                        } else {
                            remaining_hits = 0;
                        }

                    } while (remaining_hits > 0);

                    result = true;

                } else {
                    AILOG_LOG(log, "obtainer in progress.");

                    result = false;
                }

            } else {
                result = false;
            }

        } else {
            AILOG_LOG(log, "no new units needed.");

            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

UnitInfo* TaskKillUnit::FindClosestCombatUnit(SmartList<UnitInfo>* units_, UnitInfo* unit, int32_t* distance,
                                              TransporterMap* map) {
    uint16_t task_priority = GetPriority();

    for (auto it = units_->Begin(), it_end = units_->End(); it != it_end; ++it) {
        if ((*it).ammo > 0 && Task_IsRecruitable(it->Get(), m_team, task_priority)) {
            if (IsUnitSuitable(*it)) {
                if (!map || map->Search(Point((*it).grid_x, (*it).grid_y))) {
                    int32_t distance_ = Access_GetSquaredDistance(it->Get(), spotted_unit->GetLastPosition());

                    if (!unit || *distance > distance_) {
                        unit = it->Get();
                        *distance = distance_;
                    }
                }
            }
        }
    }

    return unit;
}

bool TaskKillUnit::GiveOrdersToUnit(UnitInfo* unit) {
    bool result;

    if (unit->IsReadyForOrders(this) && m_parent && unit->speed > 0) {
        AILOG(log, "Kill {}: give orders to {}.",
              spotted_unit ? ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data() : "unit",
              ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data());

        if (spotted_unit && unit->ammo >= unit->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS)) {
            if (SabotageTarget(unit)) {
                result = true;

            } else {
                result = dynamic_cast<TaskAttack*>(&*m_parent)->MoveCombatUnit(this, unit);
            }

        } else {
            if (spotted_unit) {
                AILOG_LOG(log, "Removing unit, no ammunition");

            } else {
                AILOG_LOG(log, "Removing unit, task finished.");
            }

            managed_unit = unit;
            TaskManager.ClearUnitTasksAndRemindAvailable(unit);

            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

bool TaskKillUnit::SabotageTarget(UnitInfo* unit) {
    const ResourceID target_type = spotted_unit->GetUnitType();
    bool result = false;

    // a disabled target neither moves nor fires, so an infiltrator goes for it itself instead of waiting until it is
    // the one chosen among the targets around, and has a square next to it cleared that only our own units take
    if (unit->GetUnitType() == COMMANDO && spotted_unit->IsDisabled() &&
        AiAttack_IsValidSabotageTarget(unit, *spotted_unit)) {
        if (Task_IsAdjacent(*spotted_unit, unit->grid_x, unit->grid_y)) {
            if (unit->shots > 0) {
                AILOG(log, "Kill {}: {} next to the target.",
                      ResourceManager_GetUnit(target_type).GetSingularName().data(),
                      ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data());

                if (spotted_unit->IsVisible() && spotted_unit->GetVisibleUnit()->AreTherePins()) {
                    SmartPointer<Task> wait_to_attack_task(new (std::nothrow) TaskWaitToAttack(unit));

                    TaskManager.AppendTask(*wait_to_attack_task);

                } else {
                    AiAttack_ProcessAttack(unit, *spotted_unit);
                }

            } else {
                // without a shot left the infiltrator waits next to the target, unless it is in danger there
                Task_RetreatFromDanger(this, unit, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
            }

            result = true;

        } else {
            int32_t reach = unit->GetBaseValues()->GetAttribute(ATTRIB_SPEED) + 1;

            if (Access_GetSquaredDistance(unit, spotted_unit->GetLastPosition()) <= reach * reach) {
                Point site;
                int32_t projected_damage;

                if (AiAttack_ChooseSiteToSabotage(unit, *spotted_unit, &site, &projected_damage,
                                                  CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE)) {
                    if (projected_damage < unit->hits) {
                        AILOG(log, "Kill {}: move {} next to the target at [{},{}].",
                              ResourceManager_GetUnit(target_type).GetSingularName().data(),
                              ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data(), site.x + 1,
                              site.y + 1);

                        SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                            unit, this, 0, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, site, &MoveFinishedCallback));

                        unit->attack_site = site;

                        TaskManager.AppendTask(*move_task);

                        result = true;
                    }

                } else {
                    ClearSiteToSabotage(unit);
                }
            }
        }
    }

    return result;
}

void TaskKillUnit::ClearSiteToSabotage(UnitInfo* unit) {
    if (!zone) {
        const Point position = spotted_unit->GetLastPosition();
        Rect bounds;
        Point site;
        Point best_site;
        int32_t distance;
        int32_t minimum_distance{INT32_MAX};

        rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

        // the clear zone task moves away units that await orders, so only a square that such a unit of ours takes
        // and nothing else blocks can be freed; infiltrators are left alone, they may be after a target of their own
        for (int32_t direction = 0; direction < DIRECTION_COUNT; ++direction) {
            site.x = position.x + DIRECTION_OFFSETS[direction].x;
            site.y = position.y + DIRECTION_OFFSETS[direction].y;

            if (Access_IsInsideBounds(&bounds, &site) &&
                Access_IsAccessible(unit->GetUnitType(), m_team, site.x, site.y, AccessModifier_EnemySameClassBlocks)) {
                UnitInfo* blocker = Access_GetTeamUnit(site.x, site.y, m_team, MOBILE_SEA_UNIT | MOBILE_LAND_UNIT);

                if (blocker && blocker->GetUnitType() != COMMANDO &&
                    (blocker->GetOrder() == ORDER_AWAIT || blocker->GetOrder() == ORDER_SENTRY) &&
                    Task_IsReadyToTakeOrders(blocker)) {
                    distance = Access_GetSquaredDistance(unit, site);

                    if (distance < minimum_distance) {
                        best_site = site;
                        minimum_distance = distance;
                    }
                }
            }
        }

        if (minimum_distance != INT32_MAX) {
            AILOG(log, "Kill {}: clear [{},{}] next to the target for {}.",
                  ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data(), best_site.x + 1,
                  best_site.y + 1, ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data());

            zone = new (std::nothrow) Zone(unit, this);

            zone->Add(&best_site);

            AiPlayer_Teams[m_team].ClearZone(&*zone);
        }
    }
}

bool TaskKillUnit::IsUnitUsable(UnitInfo& unit) { return IsUnitSuitable(unit) && IsAttackShareLeft(); }

/* Takes a member of the attack reserve that helps to finish off a weak enemy team, past the task's demand and the
 * attack's share, when its type may fight the target.
 */
bool TaskKillUnit::AddFinisher(UnitInfo& unit) {
    const int32_t rounds = unit.GetBaseValues()->GetAttribute(ATTRIB_ROUNDS);
    bool result = false;

    if (spotted_unit && spotted_unit->GetHits() > 0 && rounds > 0 && unit.ammo >= rounds && managed_unit != unit &&
        Task_IsRecruitable(&unit, m_team, GetPriority())) {
        if (!weight_table.GetCount()) {
            FindVaildTypes();
        }

        if (weight_table.GetWeight(unit.GetUnitType())) {
            unit.RemoveTasks();
            AddUnit(unit);
            Task_RemindMoveFinished(&unit, true);

            result = true;
        }
    }

    return result;
}

bool TaskKillUnit::IsAttackShareLeft() {
    TaskAttack* attack = dynamic_cast<TaskAttack*>(m_parent.Get());

    // an attack draws units up to its share of the team's military value
    return !attack || attack->GetUnitValue() < AiPlayer_Teams[m_team].GetAttackValueShare();
}

void TaskKillUnit::UpdateDemand() {
    TaskAttack* attack = dynamic_cast<TaskAttack*>(m_parent.Get());
    const int32_t target_hits = spotted_unit->GetHits();
    int32_t wanted;

    if (spotted_unit->GetValues()->GetAttribute(ATTRIB_AMMO) > 0 && spotted_unit->GetUnitTeam() != PLAYER_TEAM_ALIEN) {
        required_damage = target_hits;
        wanted = 2 * target_hits;

    } else {
        required_damage = 1;
        wanted = target_hits;
    }

    // the fire of the defenders counts once per attack, so only its current target recruits for it
    if (attack && attack->IsCurrentTarget(this)) {
        wanted += attack->GetDefendersFire();
    }

    // the margin makes up for losses the fire estimate misses
    hits = std::min<int32_t>((wanted * 5) / 4, INT16_MAX);
}

bool TaskKillUnit::IsUnitSuitable(UnitInfo& unit) {
    bool result;

    if (spotted_unit && GameManager_TurnCounter >= recruit_turn && unit.GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) > 0 &&
        unit.ammo >= unit.GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) && managed_unit != unit) {
        if (weight_table.GetWeight(unit.GetUnitType())) {
            result = hits > GetProjectedDamage();

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

uint16_t TaskKillUnit::GetPriority() const {
    uint16_t result;

    if (spotted_unit) {
        result = m_base_priority + AiAttack_GetTargetFlags(nullptr, *spotted_unit);

    } else {
        result = m_base_priority + 0xFF;
    }

    return result;
}

std::string TaskKillUnit::WriteStatusLog() const {
    if (spotted_unit) {
        std::string result = std::format("Kill {} at [{},{}]",
                                         ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data(),
                                         spotted_unit->GetLastPositionX() + 1, spotted_unit->GetLastPositionY() + 1);
        int32_t projected_damage = GetProjectedDamage();

        if (required_damage > projected_damage) {
            result += std::format(" ({} points needed)", required_damage - projected_damage);
        } else {
            result += " (ready)";
        }

        return result;

    } else {
        return "Completed Kill Unit task.";
    }
}

Rect* TaskKillUnit::GetBounds(Rect* bounds) {
    if (spotted_unit) {
        bounds->ulx = spotted_unit->GetLastPositionX();
        bounds->uly = spotted_unit->GetLastPositionY();
        bounds->lrx = bounds->ulx + 1;
        bounds->lry = bounds->uly + 1;

    } else {
        Task::GetBounds(bounds);
    }

    return bounds;
}

uint8_t TaskKillUnit::GetType() const { return TaskType_TaskKillUnit; }

bool TaskKillUnit::IsNeeded() { return hits > GetProjectedDamage() && spotted_unit && spotted_unit->GetHits() > 0; }

void TaskKillUnit::AddUnit(UnitInfo& unit) {
    AILOG(log, "Kill {}: Add {}.",
          spotted_unit ? ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data() : "unit",
          ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data());

    if (units.Find(unit) != units.End()) {
        // a unit is counted once, with the damage it joined with
        AILOG_LOG(log, "unit already added.");

    } else if (spotted_unit) {
        unit_damages.push_back({unit, GetProjectedDamage(&unit, *spotted_unit)});

        unit.AddTask(this);
        units.PushBack(unit);

        unit.attack_site.x = 0;
        unit.attack_site.y = 0;

        if (m_parent && !m_parent->IsScheduledForTurnEnd()) {
            TaskManager.AppendReminder(new (std::nothrow) class RemindTurnEnd(*m_parent));
        }

    } else {
        AILOG_LOG(log, "unit refused.");

        TaskManager.ClearUnitTasksAndRemindAvailable(&unit);
    }
}

void TaskKillUnit::BeginTurn() {
    if (spotted_unit) {
        Point position;

        AILOG(log, "Kill {}: Begin Turn.",
              ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data());

        managed_unit = nullptr;

        position = spotted_unit->GetLastPosition();

        // a target added within reach keeps to the units on site, the others weigh their target anew and look for
        // units every turn
        if (GameManager_TurnCounter >= recruit_turn) {
            UpdateDemand();

            seek_target = true;
        }

        GetNewUnits();
        MoveUnits();
    }
}

void TaskKillUnit::ChildComplete(Task* task) {
    AILOG(log, "Kill Unit: Child Complete.");

    if (spotted_unit) {
        if (task->GetType() == TaskType_TaskObtainUnits) {
            --unit_requests;
            GetNewUnits();
        }
    }
}

void TaskKillUnit::EndTurn() {
    if (spotted_unit) {
        AILOG(log, "Kill {}: End Turn.", ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data());

        MoveUnits();
    }
}

bool TaskKillUnit::Execute(UnitInfo& unit) {
    bool result;

    if (spotted_unit) {
        AILOG(log, "Kill {}: move {} finished.",
              ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data(),
              ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data());

        if (unit.IsReadyForOrders(this) && unit.speed > 0) {
            if (Task_IsRepairDue(&unit, false)) {
                unit.RemoveTasks();

                SmartPointer<Task> repair_task(new (std::nothrow) TaskRepair(&unit));

                TaskManager.AppendTask(*repair_task);

                result = true;

            } else {
                if (AiAttack_EvaluateAssault(&unit, this, &MoveFinishedCallback)) {
                    result = true;

                } else {
                    result = GiveOrdersToUnit(&unit);
                }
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

void TaskKillUnit::RemoveSelf() {
    if (spotted_unit) {
        AILOG(log, "Kill {}: cancelled.",
              ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data());

        spotted_unit = nullptr;

        if (m_parent) {
            AILOG_LOG(log, "Notifying {} that task is finished", m_parent->WriteStatusLog());

            m_parent->ChildComplete(this);

            m_parent = nullptr;
        }

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            TaskManager.ClearUnitTasksAndRemindAvailable(it->Get());
        }

        managed_unit = nullptr;
        zone = nullptr;
        units.Clear();
        unit_damages.clear();

        TaskManager.RemoveTask(*this);
    }
}

bool TaskKillUnit::CheckReactions() { return false; }

void TaskKillUnit::RemoveUnit(UnitInfo& unit) {
    SmartPointer<Task> task(this);

    AILOG(log, "Kill {}: Remove {}",
          spotted_unit ? ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data() : "unit",
          ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data());

    units.Remove(unit);

    if (zone && zone->unit == unit) {
        zone = nullptr;
    }

    // the unit takes back exactly the damage it was counted with when it joined
    for (auto it = unit_damages.begin(); it != unit_damages.end(); ++it) {
        if (it->unit == unit) {
            unit_damages.erase(it);
            break;
        }
    }

    if (m_parent) {
        m_parent->RemoveUnit(unit);
    }

    if (!IsScheduledForTurnStart()) {
        TaskManager.AppendReminder(new (std::nothrow) class RemindTurnStart(*this));
    }
}

// a target that died in sight ends the task; one that died out of sight left its record without a unit, which the team
// targets until it forgets or disproves it
void TaskKillUnit::EventUnitDestroyed(UnitInfo& unit) {
    if (spotted_unit && spotted_unit->GetUnit() == &unit) {
        TaskAttack* attack = dynamic_cast<TaskAttack*>(m_parent.Get());

        // the attack keeps the units that can strike one of its targets this turn
        if (attack) {
            attack->PressOn(*this);
        }

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            TaskManager.ClearUnitTasksAndRemindAvailable(it->Get(), true);
        }

        units.Clear();

        RemoveSelf();
    }
}

void TaskKillUnit::EventEnemyUnitSpotted(UnitInfo& unit) {}

void TaskKillUnit::EventZoneCleared(Zone* zone_, bool status) {
    if (zone == zone_) {
        zone = nullptr;

        // the infiltrator goes on to the square cleared for it
        if (status && spotted_unit && zone_->unit->GetTask() == this) {
            AILOG(log, "Kill {}: square cleared for {}.",
                  ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetSingularName().data(),
                  ResourceManager_GetUnit(zone_->unit->GetUnitType()).GetSingularName().data());

            Task_RemindMoveFinished(&*zone_->unit, true);
        }
    }
}

int32_t TaskKillUnit::GetTotalProjectedDamage() {
    int32_t result = 0;
    TaskAttack* attack_task = dynamic_cast<TaskAttack*>(&*m_parent);

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if (attack_task->IsDestinationReached(it->Get())) {
            result += GetProjectedDamage(it->Get(), *spotted_unit);
        }
    }

    return result + GetEscortsProjectedDamage(true);
}

// the damage of the escorts at work for the members that can fire at the target where it was last seen
int32_t TaskKillUnit::GetEscortsProjectedDamage(bool on_site_only) const {
    TaskAttack* attack_task = dynamic_cast<TaskAttack*>(m_parent.Get());
    std::vector<UnitInfo*> escorts;
    int32_t result = 0;

    if (spotted_unit) {
        GetEscorts(escorts);

        for (UnitInfo* escort : escorts) {
            if (AiAttack_IsValidAttackTarget(escort, *spotted_unit) &&
                (!on_site_only || (attack_task && attack_task->IsDestinationReached(escort)))) {
                result += GetProjectedDamage(escort, *spotted_unit);
            }
        }
    }

    return result;
}

bool TaskKillUnit::MoveUnits() {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).speed > 0 && (*it).IsReadyForOrders(this)) {
            Task_RemindMoveFinished(it->Get(), false);
        }
    }

    return false;
}

SpottedUnit* TaskKillUnit::GetSpottedUnit() const { return spotted_unit.Get(); }

SmartList<UnitInfo>& TaskKillUnit::GetUnits() { return units; }

uint16_t TaskKillUnit::GetRequiredDamage() const { return required_damage; }

int32_t TaskKillUnit::GetProjectedDamage() const {
    int32_t result = 0;

    for (const auto& unit_damage : unit_damages) {
        result += unit_damage.damage;
    }

    return result + GetEscortsProjectedDamage(false);
}

// the escorts follow their protected units, so they count with the attack of those units
void TaskKillUnit::GetEscorts(std::vector<UnitInfo*>& escorts) const {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        TaskEscort_GetEscorts(it->Get(), escorts);
    }
}
