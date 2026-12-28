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

#include <algorithm>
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
#include "ticktimer.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

/* How a type stands against the target, the higher the better: the armed target outranges it, it has the target's range
 * or the target is unarmed, it outranges the armed target, or the armed target cannot hit it.
 */
enum { COUNTER_STANDING_OUTRANGED, COUNTER_STANDING_EVEN, COUNTER_STANDING_OUTRANGING, COUNTER_STANDING_OUT_OF_REACH };

/* The damage that a unit of the type and values deals to the target in a turn.
 */
static int32_t TaskKillUnit_GetDamage(ResourceID unit_type, UnitValues* values, const SpottedUnit& target) {
    return UnitsManager_GetAttackDamage(unit_type, values, target.GetUnitType(), target.GetValues(), 0) *
           values->GetAttribute(ATTRIB_ROUNDS);
}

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
              ResourceManager_GetUnit(unit->GetUnitType()).GetId());

    } else if (result != TASKMOVE_RESULT_SUCCESS || !unit_kill_task->Assault(*unit)) {
        unit_kill_task->GiveOrdersToUnit(unit);
    }
}

bool TaskKillUnit::Assault(UnitInfo& unit) {
    TaskAttack* const attack = dynamic_cast<TaskAttack*>(m_parent.Get());
    bool result;

    if (attack && !attack->DecidesAlone(unit)) {
        result = AiAttack_EvaluateAttack(&unit);

    } else {
        result = AiAttack_EvaluateAssault(&unit, this, &MoveFinishedCallback);
    }

    return result;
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

/* Whether the team has a factory that builds the type where it gets to one of the groups on its own way.
 */
static bool TaskKillUnit_IsBuiltBeside(uint16_t team, ResourceID unit_type, const std::vector<int32_t>& groups) {
    const ResourceID factory_type = AiPlayer_Teams[team].GetBuilderType(unit_type);
    bool result = false;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
         it != it_end && !result; ++it) {
        if ((*it).team == team && (*it).GetUnitType() == factory_type && (*it).hits > 0) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            result = AiPlayer_Teams[team].GetWayMap(unit_type).IsBeside(bounds, groups);
        }
    }

    return result;
}

const TaskKillUnit::FireGroups& TaskKillUnit::GetFireGroups(ResourceID unit_type) {
    size_t index = 0;

    if (fire_groups_turn != GameManager_TurnCounter || fire_groups_site != spotted_unit->GetLastPosition()) {
        fire_groups.clear();
        fire_groups_turn = GameManager_TurnCounter;
        fire_groups_site = spotted_unit->GetLastPosition();
    }

    while (index < fire_groups.size() && fire_groups[index].unit_type != unit_type) {
        ++index;
    }

    if (index == fire_groups.size()) {
        const int32_t range =
            UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], unit_type)->GetAttribute(ATTRIB_RANGE);
        const std::vector<int32_t> groups =
            AiPlayer_Teams[m_team].GetWayMap(unit_type).GetGroups(fire_groups_site, range);

        fire_groups.push_back({unit_type, groups, TaskKillUnit_IsBuiltBeside(m_team, unit_type, groups)});
    }

    return fire_groups[index];
}

/* Whether the team builds one of the valid types where it gets to the target on its own way. The task then goes
 * without units that would need a transporter.
 */
bool TaskKillUnit::IsWayNeeded() {
    bool result = false;

    for (uint32_t i = 0; i < weight_table.GetCount() && !result; ++i) {
        result = weight_table[i].unit_type != INVALID_ID && weight_table[i].weight > 0 &&
                 GetFireGroups(weight_table[i].unit_type).is_built_beside;
    }

    return result;
}

bool TaskKillUnit::IsWayOpen(UnitInfo& unit) {
    bool result = true;

    if (spotted_unit && !(unit.flags & MOBILE_AIR_UNIT)) {
        if (!weight_table.GetCount()) {
            FindVaildTypes();
        }

        if (IsWayNeeded()) {
            Rect bounds;

            unit.GetBounds(&bounds);

            result = AiPlayer_Teams[m_team]
                         .GetWayMap(unit.GetUnitType())
                         .IsBeside(bounds, GetFireGroups(unit.GetUnitType()).groups);
        }
    }

    return result;
}

/* The standing of a type against the target, by the team's current ranges.
 */
int32_t TaskKillUnit::GetStanding(ResourceID unit_type) const {
    UnitValues* const target_values = spotted_unit->GetValues();
    int32_t result = COUNTER_STANDING_EVEN;

    if (target_values->GetAttribute(ATTRIB_ATTACK) > 0) {
        const int32_t range =
            UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], unit_type)->GetAttribute(ATTRIB_RANGE);
        const int32_t target_range = target_values->GetAttribute(ATTRIB_RANGE);

        if (!Access_IsValidAttackTargetType(spotted_unit->GetUnitType(), unit_type)) {
            result = COUNTER_STANDING_OUT_OF_REACH;

        } else if (range > target_range) {
            result = COUNTER_STANDING_OUTRANGING;

        } else if (range < target_range) {
            result = COUNTER_STANDING_OUTRANGED;
        }
    }

    return result;
}

/* The valid types that the task draws for its target, without the types that the mission leaves no time to build, that
 * regenerate or that would need a transporter where another one needs none, weighed by range: four times for a type
 * that outranges an armed target or that the target cannot hit, twice for a type of the target's range or against an
 * unarmed target, once for a type that the target outranges.
 */
WeightTable TaskKillUnit::GetCounterTable() {
    WeightTable result(weight_table);

    if (spotted_unit) {
        const int32_t turns_till_mission_end = Task_EstimateTurnsTillMissionEnd();
        const bool is_way_needed = IsWayNeeded();

        for (uint32_t i = 0; i < result.GetCount(); ++i) {
            if (result[i].unit_type != INVALID_ID && result[i].weight > 0) {
                const int32_t standing = GetStanding(result[i].unit_type);

                if (UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], result[i].unit_type)
                            ->GetAttribute(ATTRIB_TURNS) > turns_till_mission_end ||
                    (ResourceManager_GetUnit(result[i].unit_type).GetFlags() & REGENERATING_UNIT) ||
                    (is_way_needed && !GetFireGroups(result[i].unit_type).is_built_beside)) {
                    result[i].weight = 0;

                } else if (standing >= COUNTER_STANDING_OUTRANGING) {
                    result[i].weight *= 4;

                } else if (standing == COUNTER_STANDING_EVEN) {
                    result[i].weight *= 2;
                }
            }
        }
    }

    return result;
}

/* Whether a unit of the type is at least as good against the target as one of the ordered type: it weighs at least as
 * much, and it stands higher, or as high with at least the range and the damage. Most units cannot hit an aircraft in
 * flight, so only an aircraft replaces an aircraft. A type that cannot hit the target replaces nothing.
 */
bool TaskKillUnit::IsEqualOrBetter(const WeightTable& table, ResourceID unit_type, ResourceID ordered_type) const {
    const bool is_aircraft = ResourceManager_GetUnit(unit_type).GetFlags() & MOBILE_AIR_UNIT;
    const bool is_aircraft_ordered = ResourceManager_GetUnit(ordered_type).GetFlags() & MOBILE_AIR_UNIT;
    bool result = false;

    if (table.GetWeight(unit_type) >= table.GetWeight(ordered_type) && (is_aircraft || !is_aircraft_ordered) &&
        Access_IsValidAttackTargetType(unit_type, spotted_unit->GetUnitType())) {
        const int32_t standing = GetStanding(unit_type);
        const int32_t ordered_standing = GetStanding(ordered_type);

        if (standing == ordered_standing) {
            UnitValues* const values = UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], unit_type);
            UnitValues* const ordered_values =
                UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], ordered_type);

            result = values->GetAttribute(ATTRIB_RANGE) >= ordered_values->GetAttribute(ATTRIB_RANGE) &&
                     TaskKillUnit_GetDamage(unit_type, values, *spotted_unit) >=
                         TaskKillUnit_GetDamage(ordered_type, ordered_values, *spotted_unit);

        } else {
            result = standing > ordered_standing;
        }
    }

    return result;
}

/* The counter table with the types that an order of the type may become: those that are equal or better, or every type
 * that the need takes once it no longer takes the ordered one.
 */
WeightTable TaskKillUnit::GetOrderTable(ResourceID unit_type) {
    const WeightTable table(GetCounterTable());
    WeightTable result(table);

    if (table.GetWeight(unit_type) > 0) {
        for (uint32_t i = 0; i < result.GetCount(); ++i) {
            if (result[i].weight > 0 && !IsEqualOrBetter(table, result[i].unit_type, unit_type)) {
                result[i].weight = 0;
            }
        }
    }

    return result;
}

/* The type against the target at this moment among the types that the factory builds and that the order may become,
 * none when there is no such type or no target.
 */
ResourceID TaskKillUnit::ChooseUnitType(ResourceID unit_type, ResourceID builder_type, const Task* child) {
    ResourceID result = INVALID_ID;

    if (spotted_unit && m_parent) {
        FindVaildTypes();

        WeightTable table(GetOrderTable(unit_type));

        for (uint32_t i = 0; i < table.GetCount(); ++i) {
            if (AiPlayer_Teams[m_team].GetBuilderType(table[i].unit_type) != builder_type) {
                table[i].weight = 0;
            }
        }

        result = table.RollUnitType();
    }

    return result;
}

/* The factory types that build a type that the order may become, by the task's present table.
 */
std::vector<ResourceID> TaskKillUnit::FindFactoryTypes(ResourceID unit_type, ResourceID builder_type,
                                                       const Task* child) {
    std::vector<ResourceID> result(1, builder_type);

    if (spotted_unit && m_parent) {
        if (!weight_table.GetCount()) {
            FindVaildTypes();
        }

        result = AiPlayer_Teams[m_team].GetFactoryTypes(GetOrderTable(unit_type), builder_type);
    }

    return result;
}

bool TaskKillUnit::GetNewUnits() {
    TransporterMap* map;
    bool is_found = false;
    bool result;

    if (spotted_unit) {
        AILOG(log, "Kill {}: Get new units ", ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetId());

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
                    const WeightTable table(GetCounterTable());
                    int32_t remaining_hits;
                    ResourceID unit_type;

                    remaining_hits = hits - GetProjectedDamage();

                    do {
                        unit_type = table.RollUnitType();

                        if (unit_type != INVALID_ID) {
                            AILOG_LOG(log, "adding {}", ResourceManager_GetUnit(unit_type).GetId());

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
        if ((*it).ammo > 0 && Task_IsRecruitable(it->Get(), m_team, task_priority, this)) {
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
              spotted_unit ? ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetId() : "unit",
              ResourceManager_GetUnit(unit->GetUnitType()).GetId());

        if (spotted_unit && unit->ammo >= unit->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS)) {
            result = dynamic_cast<TaskAttack*>(&*m_parent)->MoveCombatUnit(this, unit);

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

bool TaskKillUnit::IsUnitUsable(UnitInfo& unit) { return IsUnitSuitable(unit) && IsAttackShareLeft(); }

/* Takes a member of the attack reserve that helps to finish off a weak enemy team, past the task's demand and the
 * attack's share, when its type may fight the target.
 */
bool TaskKillUnit::AddFinisher(UnitInfo& unit) {
    const int32_t rounds = unit.GetBaseValues()->GetAttribute(ATTRIB_ROUNDS);
    bool result = false;

    if (spotted_unit && spotted_unit->GetHits() > 0 && rounds > 0 && unit.ammo >= rounds && managed_unit != unit &&
        Task_IsRecruitable(&unit, m_team, GetPriority()) && IsTypeUsable(unit.GetUnitType())) {
        unit.RemoveTasks();
        AddUnit(unit);
        Task_RemindMoveFinished(&unit, true);

        result = true;
    }

    return result;
}

bool TaskKillUnit::IsTypeUsable(ResourceID unit_type) {
    if (!weight_table.GetCount()) {
        FindVaildTypes();
    }

    return weight_table.GetWeight(unit_type) > 0;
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
            result = hits > GetProjectedDamage() && IsWayOpen(unit);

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
        std::string result =
            std::format("Kill {} at [{},{}]", ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetId(),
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
    AILOG(log, "Kill {}: Add {}.", spotted_unit ? ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetId() : "unit",
          ResourceManager_GetUnit(unit.GetUnitType()).GetId());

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

        AILOG(log, "Kill {}: Begin Turn.", ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetId());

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
        AILOG(log, "Kill {}: End Turn.", ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetId());

        MoveUnits();
    }
}

bool TaskKillUnit::Execute(UnitInfo& unit) {
    bool result;

    if (spotted_unit) {
        AILOG(log, "Kill {}: move {} finished.", ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetId(),
              ResourceManager_GetUnit(unit.GetUnitType()).GetId());

        if (unit.IsReadyForOrders(this) && unit.speed > 0) {
            if (Task_IsRepairDue(&unit, false)) {
                unit.RemoveTasks();

                SmartPointer<Task> repair_task(new (std::nothrow) TaskRepair(&unit));

                TaskManager.AppendTask(*repair_task);

                result = true;

            } else {
                TaskAttack* const attack = dynamic_cast<TaskAttack*>(m_parent.Get());

                if (attack && attack->ExecuteStrike(*this, unit, &result)) {
                    AILOG_LOG(log, "Takes part in the strike.");

                } else if (Assault(unit)) {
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
        AILOG(log, "Kill {}: cancelled.", ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetId());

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
        units.Clear();
        unit_damages.clear();

        TaskManager.RemoveTask(*this);
    }
}

bool TaskKillUnit::CheckReactions() { return false; }

void TaskKillUnit::RemoveUnit(UnitInfo& unit) {
    SmartPointer<Task> task(this);

    AILOG(log, "Kill {}: Remove {}",
          spotted_unit ? ResourceManager_GetUnit(spotted_unit->GetUnitType()).GetId() : "unit",
          ResourceManager_GetUnit(unit.GetUnitType()).GetId());

    units.Remove(unit);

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

        // the attack keeps the units for its other targets, first those that can strike one of them this turn
        if (attack) {
            attack->PressOn(*this);
            attack->KeepUnits(*this);
        }

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            TaskManager.ClearUnitTasksAndRemindAvailable(it->Get(), true);
        }

        units.Clear();

        RemoveSelf();
    }
}

void TaskKillUnit::EventEnemyUnitSpotted(UnitInfo& unit) {}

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

void TaskKillUnit::GetUnitDamages(std::vector<UnitDamage>& damages) const {
    std::vector<UnitInfo*> escorts;

    damages.insert(damages.end(), unit_damages.begin(), unit_damages.end());

    if (spotted_unit) {
        GetEscorts(escorts);

        for (UnitInfo* escort : escorts) {
            if (AiAttack_IsValidAttackTarget(escort, *spotted_unit)) {
                damages.push_back({escort, GetProjectedDamage(escort, *spotted_unit)});
            }
        }
    }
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
