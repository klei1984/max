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

#include "taskremoverubble.hpp"

#include <format>

#include "access.hpp"
#include "ai.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "task_manager.hpp"
#include "taskmove.hpp"
#include "taskrendezvous.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

TaskRemoveRubble::TaskRemoveRubble(Task* task, UnitInfo* unit_, uint16_t priority_)
    : Task(task->GetTeam(), task, priority_) {
    target = unit_;
}

TaskRemoveRubble::~TaskRemoveRubble() {}

std::string TaskRemoveRubble::WriteStatusLog() const {
    if (!target) {
        return "Completed rubble removal";
    } else {
        return std::format("Remove rubble from [{},{}]", target->grid_x + 1, target->grid_y + 1);
    }
}

Rect* TaskRemoveRubble::GetBounds(Rect* bounds) {
    if (!target) {
        bounds = Task::GetBounds(bounds);

    } else {
        bounds->ulx = target->grid_x;
        bounds->uly = target->grid_y;
        bounds->lrx = bounds->ulx + 1;
        bounds->lry = bounds->uly + 1;
    }

    return bounds;
}

uint8_t TaskRemoveRubble::GetType() const { return TaskType_TaskRemoveRubble; }

bool TaskRemoveRubble::IsNeeded() { return !unit; }

void TaskRemoveRubble::AddUnit(UnitInfo& unit_) {
    if (!unit) {
        unit = unit_;
        unit_.AddTask(this);
        Task_RemindMoveFinished(&unit_);
    }
}

void TaskRemoveRubble::Init() {
    if (!unit) {
        ObtainUnit();
    }
}

void TaskRemoveRubble::EndTurn() {
    if (target && unit) {
        Execute(*unit);
    }
}

bool TaskRemoveRubble::Execute(UnitInfo& unit_) {
    bool result;

    if (unit_.IsReadyForOrders(this)) {
        UnitInfo* rubble = nullptr;
        Point site;

        if (target) {
            site = GetClearingSite(unit_, *target);
            rubble = Access_GetRemovableRubble(unit_.team, site.x, site.y);
        }

        if (rubble && !IsDangerous(unit_, site)) {
            AILOG(log, "Remove Rubble: move finished.");

            if (unit_.GetBaseValues()->GetAttribute(ATTRIB_STORAGE) != unit_.storage) {
                if (unit_.grid_x == site.x && unit_.grid_y == site.y) {
                    if (GameManager_IsActiveTurn(m_team)) {
                        unit_.build_time = (rubble->flags & BUILDING) ? 4 : 1;

                        UnitsManager_SetNewOrder(&unit_, ORDER_REQUEST_COMMAND, ORDER_CLEAR, ORDER_STATE_INIT,
                                                 {.parent = rubble});
                    }

                    result = true;

                } else if (unit_.speed) {
                    if (Task_RetreatFromDanger(this, &unit_, CAUTION_LEVEL_AVOID_ALL_DAMAGE)) {
                        result = true;

                    } else {
                        SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                            &unit_, this, 0, CAUTION_LEVEL_AVOID_ALL_DAMAGE, site, &MoveFinishedCallback));

                        TaskManager.AppendTask(*move_task);

                        result = true;
                    }

                } else {
                    result = false;
                }

            } else {
                result = DumpMaterials(&unit_);
            }

        } else {
            if (!target) {
                AILOG(log, "Remove Rubble: {} id {} gives up, no target.",
                      ResourceManager_GetUnit(unit_.GetUnitType()).GetId(), unit_.GetId());

            } else if (!rubble) {
                AILOG(log, "Remove Rubble: {} id {} gives up, no removable rubble at [{},{}].",
                      ResourceManager_GetUnit(unit_.GetUnitType()).GetId(), unit_.GetId(), site.x + 1, site.y + 1);

            } else {
                AILOG(log,
                      "Remove Rubble: {} id {} gives up, {} id {} at [{},{}] for {} id {} at [{},{}] is dangerous.",
                      ResourceManager_GetUnit(unit_.GetUnitType()).GetId(), unit_.GetId(),
                      ResourceManager_GetUnit(rubble->GetUnitType()).GetId(), rubble->GetId(), rubble->grid_x + 1,
                      rubble->grid_y + 1, ResourceManager_GetUnit(target->GetUnitType()).GetId(), target->GetId(),
                      target->grid_x + 1, target->grid_y + 1);
            }

            RemoveTask();

            result = true;
        }

    } else {
        result = false;
    }

    return result;
}

// the removable rubble test checks every square of the rubble but the site, so the bulldozer never blocks itself
Point TaskRemoveRubble::GetClearingSite(UnitInfo& bulldozer, UnitInfo& rubble) {
    const int32_t size = (rubble.GetUnitType() == LRGRUBLE) ? 2 : 1;

    if (bulldozer.grid_x >= rubble.grid_x && bulldozer.grid_x < rubble.grid_x + size &&
        bulldozer.grid_y >= rubble.grid_y && bulldozer.grid_y < rubble.grid_y + size) {
        return Point(bulldozer.grid_x, bulldozer.grid_y);
    }

    return Point(rubble.grid_x, rubble.grid_y);
}

bool TaskRemoveRubble::IsDangerous(UnitInfo& unit_, Point site) {
    return Ai_IsDangerousLocation(&unit_, site, CAUTION_LEVEL_AVOID_ALL_DAMAGE);
}

// the tests a bulldozer of the task would give up on, made before one is asked for
bool TaskRemoveRubble::IsClearable(UnitInfo& bulldozer, UnitInfo& rubble) {
    const Point site = GetClearingSite(bulldozer, rubble);

    return Access_GetRemovableRubble(bulldozer.team, site.x, site.y) &&
           !AiPlayer_Teams[bulldozer.team].IsClearingBlocked(Point(rubble.grid_x, rubble.grid_y)) &&
           !IsDangerous(bulldozer, site);
}

TaskRemoveRubble* TaskRemoveRubble::FindTask(const UnitInfo& obstacle, uint16_t team) {
    TaskRemoveRubble* result = nullptr;

    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end && !result;
         ++it) {
        if ((*it).GetTeam() == team &&
            ((*it).GetType() == TaskType_TaskRemoveRubble || (*it).GetType() == TaskType_TaskRemoveMines)) {
            TaskRemoveRubble* const task = dynamic_cast<TaskRemoveRubble*>(it->Get());

            if (task->target == &obstacle) {
                result = task;
            }
        }
    }

    return result;
}

void TaskRemoveRubble::RemoveSelf() {
    m_parent = nullptr;

    RemoveTask();
}

/* A site asks for another unit when the task loses its own. The scavenging gives the rubble to its next free bulldozer
 * instead.
 */
void TaskRemoveRubble::RemoveUnit(UnitInfo& unit_) {
    if (unit == unit_) {
        unit = nullptr;

        if (target && m_parent && m_parent->GetType() == TaskType_TaskScavenge) {
            RemoveTask();

        } else if (target) {
            ObtainUnit();
        }
    }
}

void TaskRemoveRubble::RemoveTask() {
    SmartPointer<Task> task(this);

    if (m_parent) {
        m_parent->ChildComplete(this);
    }

    target = nullptr;
    m_parent = nullptr;

    if (unit) {
        TaskManager.ClearUnitTasksAndRemindAvailable(&*unit);
        unit = nullptr;
    }

    TaskManager.RemoveTask(*this);
}

/* A trip to the rubble or mine that is blocked ends the task, and the team leaves the place out for some turns.
 */
void TaskRemoveRubble::MoveFinishedCallback(Task* task, UnitInfo* unit_, char result) {
    TaskRemoveRubble* const clearing = dynamic_cast<TaskRemoveRubble*>(task);

    if (result == TASKMOVE_RESULT_SUCCESS) {
        Task_RemindMoveFinished(unit_);

    } else if (result == TASKMOVE_RESULT_BLOCKED && clearing->target && clearing->unit == unit_) {
        const Point site(clearing->target->grid_x, clearing->target->grid_y);

        AILOG(log, "Remove Rubble: {} id {} gives up, no way to {} id {} at [{},{}].",
              ResourceManager_GetUnit(unit_->GetUnitType()).GetId(), unit_->GetId(),
              ResourceManager_GetUnit(clearing->target->GetUnitType()).GetId(), clearing->target->GetId(), site.x + 1,
              site.y + 1);

        AiPlayer_Teams[clearing->GetTeam()].AddBlockedClearing(site);

        clearing->RemoveTask();
    }
}

void TaskRemoveRubble::DumpFinishedCallback(Task* task, UnitInfo* unit_, char result) {
    if (result == TASKMOVE_RESULT_SUCCESS) {
        Task_RemindMoveFinished(unit_);
    }
}

bool TaskRemoveRubble::DumpMaterials(UnitInfo* unit_) {
    bool result;

    if (unit_->speed) {
        UnitInfo* best_unit = nullptr;
        int32_t distance;
        int32_t minimum_distance{INT32_MAX};

        AILOG(log, "Remove Rubble: attempt to dump materials.");

        for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
             ++it) {
            if ((*it).team == m_team && (*it).storage < (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE) &&
                (*it).hits > 0 &&
                ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType() == Unit::CargoType::CARGO_TYPE_RAW) {
                Complex* complex = (*it).GetComplex();

                for (auto building = UnitsManager_StationaryUnits.Begin(),
                          building_end = UnitsManager_StationaryUnits.End();
                     building != building_end; ++building) {
                    if ((*building).GetComplex() == complex) {
                        if (Task_IsAdjacent(building->Get(), unit_->grid_x, unit_->grid_y)) {
                            if (GameManager_IsActiveTurn(m_team) &&
                                UnitsManager_IsValidPartner(unit_, it->Get(), ORDER_TRANSFER)) {
                                unit_->transfer_cargo =
                                    std::min(static_cast<int32_t>(unit_->storage),
                                             (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE) - (*it).storage);
                                UnitsManager_SetNewOrder(unit_, ORDER_REQUEST_COMMAND, ORDER_TRANSFER, ORDER_STATE_INIT,
                                                         {.parent = it->Get()});
                            }

                            result = true;

                            return result;

                        } else {
                            distance = Access_GetApproximateDistance(building->Get(), unit_);

                            if (!best_unit || distance < minimum_distance) {
                                minimum_distance = distance;

                                best_unit = building->Get();
                            }
                        }
                    }
                }
            }
        }

        if (best_unit) {
            SmartPointer<Task> rendezvous_task(new (std::nothrow)
                                                   TaskRendezvous(unit_, best_unit, this, &DumpFinishedCallback));

            TaskManager.AppendTask(*rendezvous_task);

            result = true;

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void TaskRemoveRubble::ObtainUnit() {
    SmartPointer<TaskObtainUnits> obtain_task(new (std::nothrow) TaskObtainUnits(this, DeterminePosition()));
    obtain_task->AddUnit(BULLDOZR);

    TaskManager.AppendTask(*obtain_task);
}
