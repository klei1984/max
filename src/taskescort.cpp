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

#include "taskescort.hpp"

#include <format>

#include "access.hpp"
#include "aiattack.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "task_manager.hpp"
#include "taskmove.hpp"
#include "taskobtainunits.hpp"
#include "taskreload.hpp"
#include "taskrepair.hpp"
#include "tasktransport.hpp"
#include "taskupgrade.hpp"
#include "transportermap.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

bool TaskEscort::IssueOrders(UnitInfo* unit) {
    bool result;

    if (Task_IsReadyToTakeOrders(&*target) || target->GetOrder() == ORDER_MOVE_TO_ATTACK) {
        Point target_location(target->grid_x, target->grid_y);
        Point unit_location(unit->grid_x, unit->grid_y);
        Point position;
        auto info_map = AiPlayer_Teams[m_team].GetInfoMap();
        int16_t** damage_potential_map =
            AiPlayer_Teams[m_team].GetDamagePotentialMap(unit, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
        Rect bounds;
        ResourceID escort_type = INVALID_ID;

        rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

        if (Task_GetReadyUnitsCount(m_team, AIRTRANS) > 0) {
            escort_type = AIRTRANS;

        } else if (Task_GetReadyUnitsCount(m_team, SEATRANS) > 0) {
            escort_type = SEATRANS;

        } else if ((unit->GetUnitType() == COMMANDO || unit->GetUnitType() == INFANTRY) &&
                   Task_GetReadyUnitsCount(m_team, CLNTRANS) > 0) {
            escort_type = CLNTRANS;

        } else if (Task_GetReadyUnitsCount(m_team, AIRPLT) > 0) {
            escort_type = AIRTRANS;

        } else if (Task_GetReadyUnitsCount(m_team, SHIPYARD) > 0) {
            escort_type = SEATRANS;
        }

        if (damage_potential_map) {
            TransporterMap transporter_map(unit, 0x01, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, escort_type);
            int32_t distance;
            int32_t minimum_distance = Access_GetApproximateDistance(unit_location, target_location) / 2;
            int32_t unit_hits = unit->hits;

            for (int32_t range = 1; range < minimum_distance; ++range) {
                position.x = target_location.x - range;
                position.y = target_location.y + range;

                for (int32_t direction = 0; direction < 8; direction += 2) {
                    for (int32_t index = 0; index < range * 2; ++index) {
                        position += DIRECTION_OFFSETS[direction];

                        if (Access_IsInsideBounds(&bounds, &position) &&
                            damage_potential_map[position.x][position.y] < unit_hits) {
                            distance =
                                (Access_GetApproximateDistance(unit->grid_x - position.x, unit->grid_y - position.y) /
                                 4) +
                                Access_GetApproximateDistance(position, target_location) / 2;

                            if (distance < minimum_distance &&
                                !(info_map[position.x][position.y] & INFO_MAP_CLEAR_OUT_ZONE) &&
                                transporter_map.Search(position) &&
                                Access_IsAccessible(unit->GetUnitType(), m_team, position.x, position.y,
                                                    AccessModifier_SameClassBlocks)) {
                                unit_location = position;
                                minimum_distance = distance;
                            }
                        }
                    }
                }
            }

            if (unit_location.x == unit->grid_x && unit_location.y == unit->grid_y) {
                result = false;

            } else {
                unit->attack_site = unit_location;

                SmartPointer<TaskMove> move_task(new (std::nothrow)
                                                     TaskMove(unit, this, 0, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE,
                                                              unit_location, &TaskTransport_MoveFinishedCallback));

                move_task->SetFinishOnArrival(true);

                TaskManager.AppendTask(*move_task);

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

void TaskEscort::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    if (dynamic_cast<TaskEscort*>(task)->IsNeeded()) {
        if (result != TASKMOVE_RESULT_SUCCESS || !AiAttack_EvaluateAssault(unit, task, &MoveFinishedCallback)) {
            if (unit->IsReadyForOrders(task)) {
                dynamic_cast<TaskEscort*>(task)->IssueOrders(unit);
            }
        }
    }
}

TaskEscort::TaskEscort(UnitInfo* unit, ResourceID unit_type_) : Task(unit->team, nullptr, TASK_PRIORITY_ESCORT) {
    target = unit;
    unit_type = unit_type_;
    is_escort_requested = 0;
    attack_turn = -1;
}

TaskEscort::~TaskEscort() {}

bool TaskEscort::IsUnitTransferable(UnitInfo& unit) {
    return (!target || target->hits == 0 || escort != unit || !IsNeeded());
}

std::string TaskEscort::WriteStatusLog() const {
    if (target) {
        return std::format("Escort {} at [{},{}]",
                           ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(), target->grid_x + 1,
                           target->grid_y + 1);
    } else {
        return "Completed escort task";
    }
}

uint8_t TaskEscort::GetType() const { return TaskType_TaskEscort; }

// an escort works while its protected unit belongs to an attack or is on its way to one, and to the end of that turn
bool TaskEscort::IsNeeded() {
    if (!target || target->hits == 0 || target->team != m_team) {
        return false;
    }

    if (Task_GetAttack(&*target)) {
        attack_turn = GameManager_TurnCounter;
    }

    return attack_turn == GameManager_TurnCounter;
}

void TaskEscort::AddUnit(UnitInfo& unit) {
    if (!escort && unit_type == unit.GetUnitType() && target) {
        escort = unit;
        escort->AddTask(this);
        escort->ScheduleDelayedTasks(true);
        is_escort_requested = 0;
    }
}

void TaskEscort::Init() {
    target->AddDelayedTask(this);
    RemindTurnStart(true);
}

// the turn start keeps the escort of a unit that may join a new attack in the same turn
void TaskEscort::BeginTurn() { ManageEscort(false); }

// a request ends with a unit or, once the escort is no longer needed, without one
void TaskEscort::ChildComplete(Task* task) {
    if (task->GetType() == TaskType_TaskObtainUnits) {
        is_escort_requested = false;
    }
}

void TaskEscort::EndTurn() { ManageEscort(true); }

void TaskEscort::ManageEscort(bool is_release_allowed) {
    if (target) {
        if (target->hits > 0 && target->team == m_team) {
            if (escort) {
                if (!IsNeeded()) {
                    if (is_release_allowed && Task_GetRoot(escort->GetTask()) == this) {
                        ReleaseEscort();
                    }

                } else if (escort->IsReadyForOrders(this)) {
                    if (escort->ammo < escort->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS)) {
                        SmartPointer<Task> reload_task(new (std::nothrow) TaskReload(&*escort));

                        TaskManager.AppendTask(*reload_task);

                    } else if (escort->hits < escort->GetBaseValues()->GetAttribute(ATTRIB_HITS) / 2 &&
                               ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_APPRENTICE) {
                        SmartPointer<Task> repair_task(new (std::nothrow) TaskRepair(&*escort));

                        TaskManager.AppendTask(*repair_task);

                    } else if (!(escort->flags & REGENERATING_UNIT) &&
                               ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_EXPERT &&
                               AiPlayer_Teams[escort->team].ShouldUpgradeUnit(&*escort)) {
                        SmartPointer<Task> upgrade_task(new (std::nothrow) TaskUpgrade(&*escort));

                        TaskManager.AppendTask(*upgrade_task);

                    } else if (escort->speed > 0) {
                        Task_RemindMoveFinished(&*escort, true);
                    }
                }

            } else {
                if (!is_escort_requested && IsNeeded()) {
                    if (unit_type == FIGHTER || unit_type == SP_FLAK || unit_type == FASTBOAT) {
                        SmartList<UnitInfo>::Iterator it;

                        for (it = UnitsManager_StationaryUnits.Begin(); it != UnitsManager_StationaryUnits.End();
                             ++it) {
                            if ((*it).team != m_team && (*it).GetUnitType() == AIRPLT) {
                                break;
                            }
                        }

                        if (it == UnitsManager_StationaryUnits.End()) {
                            for (it = UnitsManager_MobileAirUnits.Begin(); it != UnitsManager_MobileAirUnits.End();
                                 ++it) {
                                if ((*it).team != m_team) {
                                    break;
                                }
                            }
                        }

                        if (it == UnitsManager_MobileAirUnits.End()) {
                            return;
                        }
                    }

                    AILOG(log, "Escort: request {} for {} id {}.",
                          ResourceManager_GetUnit(unit_type).GetSingularName().data(),
                          ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(), target->GetId());

                    SmartPointer<TaskObtainUnits> obtain_unit_task(
                        new (std::nothrow) TaskObtainUnits(this, Point(target->grid_x, target->grid_y)));

                    obtain_unit_task->AddUnit(unit_type);

                    TaskManager.AppendTask(*obtain_unit_task);

                    is_escort_requested = true;
                }
            }

        } else {
            RemoveSelf();
        }
    }
}

void TaskEscort::ReleaseEscort() {
    SmartPointer<UnitInfo> unit(escort);

    AILOG(log, "Escort: release {} id {}, {} id {} is not in an attack.",
          ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data(), unit->GetId(),
          ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(), target->GetId());

    escort = nullptr;

    TaskManager.ClearUnitTasksAndRemindAvailable(&*unit);
}

bool TaskEscort::Execute(UnitInfo& unit) {
    bool result;

    if (target) {
        if (target->hits > 0) {
            if (escort == unit) {
                if (unit.speed > 0 && unit.IsReadyForOrders(this)) {
                    if (Task_RetreatFromDanger(this, &unit, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE)) {
                        result = true;

                    } else if (!IsNeeded()) {
                        result = false;

                    } else if (AiAttack_EvaluateAssault(&unit, this, &MoveFinishedCallback)) {
                        result = true;

                    } else {
                        result = IssueOrders(&unit);
                    }

                } else {
                    result = false;
                }

            } else {
                result = false;
            }

        } else {
            RemoveSelf();

            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void TaskEscort::RemoveSelf() {
    if (escort) {
        escort->RemoveTask(this, false);

        Task_RemoveMovementTasks(&*escort);
    }

    if (target) {
        target->RemoveDelayedTask(this);
    }

    target = nullptr;
    escort = nullptr;

    TaskManager.RemoveTask(*this);
}

void TaskEscort::RemoveUnit(UnitInfo& unit) {
    if (escort == unit) {
        escort = nullptr;
    }
}

// the escort while it serves this task, not while it is away to reload, repair or upgrade
UnitInfo* TaskEscort::GetEscortAtWork() {
    if (escort && escort->hits > 0 && escort->team == m_team && Task_GetRoot(escort->GetTask()) == this) {
        return &*escort;
    }

    return nullptr;
}

static bool TaskEscort_IsAntiAir(ResourceID unit_type) { return Access_IsValidAttackTargetType(unit_type, FIGHTER); }

// MAX 1's escorts per unit type, except that a unit that fires at aircraft itself gets no escort that fires at aircraft
void TaskEscort_AppendEscorts(UnitInfo* unit) {
    ResourceID escort_types[2]{INVALID_ID, INVALID_ID};

    switch (unit->GetUnitType()) {
        case MISSLLCH:
        case SCANNER: {
            escort_types[0] = TANK;
            escort_types[1] = SP_FLAK;
        } break;

        case BOMBER:
        case AWAC:
        case FASTBOAT:
        case SP_FLAK: {
            escort_types[0] = FIGHTER;
        } break;
    }

    for (const ResourceID escort_type : escort_types) {
        if (escort_type != INVALID_ID &&
            !(TaskEscort_IsAntiAir(escort_type) && TaskEscort_IsAntiAir(unit->GetUnitType()))) {
            SmartPointer<Task> escort(new (std::nothrow) TaskEscort(unit, escort_type));

            TaskManager.AppendTask(*escort);
        }
    }
}

// the escorts at work for a unit, found through the escort tasks that the unit holds as delayed tasks
void TaskEscort_GetEscorts(UnitInfo* unit, std::vector<UnitInfo*>& escorts) {
    for (auto it = unit->delayed_tasks.Begin(), it_end = unit->delayed_tasks.End(); it != it_end; ++it) {
        if ((*it).GetType() == TaskType_TaskEscort) {
            UnitInfo* escort = dynamic_cast<TaskEscort*>(it->Get())->GetEscortAtWork();

            if (escort) {
                escorts.push_back(escort);
            }
        }
    }
}
