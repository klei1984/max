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

        if (target) {
            rubble = Access_GetRemovableRubble(unit_.team, target->grid_x, target->grid_y);
        }

        if (rubble && !IsDangerous(unit_, *rubble)) {
            target = rubble;

            AILOG(log, "Remove Rubble: move finished.");

            if (unit_.GetBaseValues()->GetAttribute(ATTRIB_STORAGE) != unit_.storage) {
                if (unit_.grid_x == target->grid_x && unit_.grid_y == target->grid_y) {
                    if (GameManager_IsActiveTurn(m_team)) {
                        unit_.SetParent(&*target);

                        unit_.build_time = (target->flags & BUILDING) ? 4 : 1;

                        UnitsManager_SetNewOrder(&unit_, ORDER_CLEAR, ORDER_STATE_INIT);
                    }

                    result = true;

                } else if (unit_.speed) {
                    if (Task_RetreatFromDanger(this, &unit_, CAUTION_LEVEL_AVOID_ALL_DAMAGE)) {
                        result = true;

                    } else {
                        SmartPointer<TaskMove> move_task(
                            new (std::nothrow) TaskMove(&unit_, this, 0, CAUTION_LEVEL_AVOID_ALL_DAMAGE,
                                                        Point(target->grid_x, target->grid_y), &MoveFinishedCallback));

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
                      ResourceManager_GetUnit(unit_.GetUnitType()).GetSingularName().data(), unit_.GetId());

            } else if (!rubble) {
                AILOG(log, "Remove Rubble: {} id {} gives up, no removable rubble at [{},{}].",
                      ResourceManager_GetUnit(unit_.GetUnitType()).GetSingularName().data(), unit_.GetId(),
                      target->grid_x + 1, target->grid_y + 1);

            } else {
                AILOG(log,
                      "Remove Rubble: {} id {} gives up, {} id {} at [{},{}] for {} id {} at [{},{}] is dangerous.",
                      ResourceManager_GetUnit(unit_.GetUnitType()).GetSingularName().data(), unit_.GetId(),
                      ResourceManager_GetUnit(rubble->GetUnitType()).GetSingularName().data(), rubble->GetId(),
                      rubble->grid_x + 1, rubble->grid_y + 1,
                      ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(), target->GetId(),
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

bool TaskRemoveRubble::IsDangerous(UnitInfo& unit_, UnitInfo& rubble) {
    return Ai_IsDangerousLocation(&unit_, Point(rubble.grid_x, rubble.grid_y), CAUTION_LEVEL_AVOID_ALL_DAMAGE);
}

// the tests a bulldozer of the task would give up on, made before one is asked for
bool TaskRemoveRubble::IsClearable(UnitInfo& bulldozer, UnitInfo& rubble) {
    UnitInfo* removable = Access_GetRemovableRubble(bulldozer.team, rubble.grid_x, rubble.grid_y);

    return removable && !IsDangerous(bulldozer, *removable);
}

void TaskRemoveRubble::RemoveSelf() {
    m_parent = nullptr;

    RemoveTask();
}

void TaskRemoveRubble::RemoveUnit(UnitInfo& unit_) {
    if (unit == unit_) {
        unit = nullptr;

        if (target) {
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

void TaskRemoveRubble::MoveFinishedCallback(Task* task, UnitInfo* unit_, char result) {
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
                            if (GameManager_IsActiveTurn(m_team)) {
                                unit_->transfer_cargo =
                                    std::min(static_cast<int32_t>(unit_->storage),
                                             (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE) - (*it).storage);
                                unit_->SetParent(it->Get());

                                UnitsManager_SetNewOrder(unit_, ORDER_TRANSFER, ORDER_STATE_INIT);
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
                                                   TaskRendezvous(unit_, best_unit, this, &MoveFinishedCallback));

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
