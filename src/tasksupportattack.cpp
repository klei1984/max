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

#include "tasksupportattack.hpp"

#include "aiattack.hpp"
#include "ailog.hpp"
#include "task_manager.hpp"
#include "taskattack.hpp"
#include "taskgetmaterials.hpp"
#include "taskmove.hpp"
#include "taskrepair.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

void TaskSupportAttack::ObtainUnits(uint32_t unit_flags_) {
    bool needs_supply_unit = true;
    bool needs_repair_unit = true;
    int32_t highest_scan;

    AILOG(log, "Support attack: get units");

    unit_flags = unit_flags_;

    if (unit_flags & MOBILE_LAND_UNIT) {
        needs_supply_unit = false;
        needs_repair_unit = false;
    }

    if (unit_flags & MOBILE_SEA_UNIT) {
        needs_supply_unit = false;
    }

    highest_scan = dynamic_cast<TaskAttack*>(&*m_parent)->GetHighestScan();

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if (((*it).flags & unit_flags) && AiAttack_GetTargetValue(it->Get()) <= highest_scan) {
            if ((*it).GetUnitType() == CARGOSHP || (*it).GetUnitType() == SPLYTRCK || (*it).GetUnitType() == REPAIR) {
                if ((*it).IsReadyForOrders(this) && (*it).storage < 5) {
                    SmartPointer<Task> get_materials_task(new (std::nothrow) TaskGetMaterials(this, it->Get(), 5));

                    TaskManager.AppendTask(*get_materials_task);
                }

                if ((*it).GetUnitType() == REPAIR) {
                    needs_repair_unit = true;

                } else {
                    needs_supply_unit = true;
                }
            }

        } else {
            TaskManager.ClearUnitTasksAndRemindAvailable(it->Get());
        }
    }

    if ((!needs_supply_unit && unit_type1 == INVALID_ID) || (!needs_repair_unit && unit_type2 == INVALID_ID)) {
        SmartPointer<TaskObtainUnits> obtain_units_task(new (std::nothrow) TaskObtainUnits(this, DeterminePosition()));

        if (!needs_supply_unit && unit_type1 == INVALID_ID) {
            if ((unit_flags & MOBILE_SEA_UNIT) && !(unit_flags & MOBILE_LAND_UNIT)) {
                unit_type1 = CARGOSHP;

            } else {
                unit_type1 = SPLYTRCK;
            }

            obtain_units_task->AddUnit(unit_type1);
        }

        if (!needs_repair_unit && unit_type2 == INVALID_ID && (unit_flags & MOBILE_LAND_UNIT)) {
            unit_type2 = REPAIR;

            obtain_units_task->AddUnit(unit_type2);
        }

        TaskManager.AppendTask(*obtain_units_task);
    }
}

bool TaskSupportAttack::IssueOrders(UnitInfo* unit) {
    bool result;

    if (unit->IsReadyForOrders(this) && m_parent && unit->speed > 0) {
        AILOG(log, "Support attack: give orders to {}.", ResourceManager_GetUnit(unit->GetUnitType()).GetId());

        if (unit->ammo >= unit->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS)) {
            if (Task_IsRepairDue(unit, false)) {
                unit->RemoveTasks();

                SmartPointer<Task> repair_task(new (std::nothrow) TaskRepair(unit));

                TaskManager.AppendTask(*repair_task);

                result = true;

            } else {
                result = dynamic_cast<TaskAttack*>(&*m_parent)->MoveCombatUnit(this, unit);
            }

        } else {
            AILOG_LOG(log, "Removing unit, low on ammunition.");

            TaskManager.ClearUnitTasksAndRemindAvailable(unit);

            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void TaskSupportAttack::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    if (result != TASKMOVE_RESULT_SUCCESS || !AiAttack_EvaluateAssault(unit, task, &MoveFinishedCallback)) {
        dynamic_cast<TaskSupportAttack*>(task)->IssueOrders(unit);
    }
}

TaskSupportAttack::TaskSupportAttack(Task* task) : Task(task->GetTeam(), task, TASK_PRIORITY_SUPPORT_ATTACK) {
    unit_flags = 0;
    unit_type1 = INVALID_ID;
    unit_type2 = INVALID_ID;
}

TaskSupportAttack::~TaskSupportAttack() {}

bool TaskSupportAttack::IsUnitUsable(UnitInfo& unit) { return false; }

/* The supply and repair units that go with an attack stay free for what needs them more.
 */
bool TaskSupportAttack::RefusesUnits(uint16_t task_priority) const { return false; }

std::string TaskSupportAttack::WriteStatusLog() const { return "Support attack."; }

Rect* TaskSupportAttack::GetBounds(Rect* bounds) {
    Rect* result;

    if (m_parent) {
        result = m_parent->GetBounds(bounds);

    } else {
        result = Task::GetBounds(bounds);
    }

    return result;
}

uint8_t TaskSupportAttack::GetType() const { return TaskType_TaskSupportAttack; }

bool TaskSupportAttack::IsNeeded() { return m_parent != nullptr; }

void TaskSupportAttack::AddUnit(UnitInfo& unit) {
    if (m_parent) {
        unit.AddTask(this);
        units.PushBack(unit);
        unit.attack_site.x = 0;
        unit.attack_site.y = 0;

        if (unit.GetUnitType() == CARGOSHP || unit.GetUnitType() == SPLYTRCK) {
            unit_type1 = INVALID_ID;
        }

        if (unit.GetUnitType() == REPAIR) {
            unit_type2 = INVALID_ID;
        }

        if ((unit.GetUnitType() == CARGOSHP || unit.GetUnitType() == SPLYTRCK || unit.GetUnitType() == REPAIR) &&
            unit.storage < 5) {
            SmartPointer<Task> get_materials_task(new (std::nothrow) TaskGetMaterials(this, &unit, 5));

            TaskManager.AppendTask(*get_materials_task);
        }

    } else {
        TaskManager.ClearUnitTasksAndRemindAvailable(&unit);
    }
}

void TaskSupportAttack::BeginTurn() {
    if (m_parent) {
        ObtainUnits(dynamic_cast<TaskAttack*>(&*m_parent)->GetAccessFlags());

        if (!IsScheduledForTurnEnd()) {
            TaskManager.AppendReminder(new (std::nothrow) class RemindTurnEnd(*this));
        }
    }
}

void TaskSupportAttack::EndTurn() { AddReminders(); }

bool TaskSupportAttack::Execute(UnitInfo& unit) {
    bool result;

    AILOG(log, "Support attack: think about moving {}", ResourceManager_GetUnit(unit.GetUnitType()).GetId());

    if (m_parent) {
        if (unit.IsReadyForOrders(this)) {
            if (AiAttack_EvaluateAssault(&unit, this, &MoveFinishedCallback)) {
                if (AiAttack_EvaluateAttack(&unit)) {
                    result = true;

                } else {
                    result = true;
                }

            } else {
                result = IssueOrders(&unit);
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

void TaskSupportAttack::RemoveSelf() {
    m_parent = nullptr;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        TaskManager.ClearUnitTasksAndRemindAvailable(it->Get());
    }

    units.Clear();

    TaskManager.RemoveTask(*this);
}

void TaskSupportAttack::RemoveUnit(UnitInfo& unit) { units.Remove(unit); }

bool TaskSupportAttack::AddReminders() {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if (AiAttack_IsReadyToMove(it->Get())) {
            return true;

        } else {
            if ((*it).IsReadyForOrders(this) && (*it).speed > 0) {
                Task_RemindMoveFinished(it->Get());
            }
        }
    }

    return false;
}

SmartList<UnitInfo>& TaskSupportAttack::GetUnits() { return units; }
