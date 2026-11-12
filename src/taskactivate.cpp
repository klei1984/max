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

#include "taskactivate.hpp"

#include <format>

#include "access.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "task_manager.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

bool TaskActivate_IsComplete(UnitInfo* unit, UnitInfo* container) {
    // the one test of a finished activation: the unit takes orders again and stands outside the unit it left
    bool result;

    if (unit->GetOrder() != ORDER_IDLE && unit->GetOrder() != ORDER_BUILD && unit->GetOrder() != ORDER_EXPLODE &&
        unit->GetOrder() != ORDER_AWAIT_SCALING && unit->GetOrderState() != ORDER_STATE_DESTROY) {
        Rect bounds;

        rect_init(&bounds, 0, 0, 0, 0);

        container->GetBounds(&bounds);

        Point position(unit->grid_x, unit->grid_y);

        result = !Access_IsInsideBounds(&bounds, &position);

    } else {
        result = false;
    }

    return result;
}

TaskActivate::TaskActivate(UnitInfo* unit, Task* task, UnitInfo* parent_)
    : Task(unit->team, task, task->GetPriority()) {
    unit_to_activate = unit;
    unit_parent = parent_;
}

TaskActivate::~TaskActivate() {}

void TaskActivate::Activate() {
    if (unit_to_activate != nullptr) {
        if (GameManager_PlayMode != PLAY_MODE_UNKNOWN) {
            if (GameManager_IsActiveTurn(m_team)) {
                if (unit_to_activate->GetTask() == this) {
                    if (unit_to_activate->GetOrder() == ORDER_IDLE || unit_to_activate->GetOrder() == ORDER_BUILD ||
                        unit_to_activate->GetOrder() == ORDER_AWAIT) {
                        if (unit_parent != nullptr) {
                            if (unit_to_activate->GetOrder() == ORDER_AWAIT) {
                                Rect bounds;

                                rect_init(&bounds, 0, 0, 0, 0);

                                unit_parent->GetBounds(&bounds);

                                Point position(unit_to_activate->grid_x, unit_to_activate->grid_y);

                                if (!Access_IsInsideBounds(&bounds, &position)) {
                                    RemindTurnEnd(true);
                                    return;
                                }

                                /* the finished building takes its builder back to the middle of the site after a
                                 * failed way off, the activation goes on from there
                                 */
                                if ((unit_parent->flags & BUILDING) &&
                                    unit_parent->GetParent() == unit_to_activate.Get() &&
                                    unit_parent->GetOrder() == ORDER_IDLE &&
                                    unit_parent->GetOrderState() == ORDER_STATE_BUILDING_READY) {
                                    return;
                                }
                            }

                            AILOG(log, "Activate {} {} at [{},{}] from {} {} at [{},{}].",
                                  ResourceManager_GetUnit(unit_to_activate->GetUnitType()).GetSingularName().data(),
                                  unit_to_activate->unit_id, unit_to_activate->grid_x + 1, unit_to_activate->grid_y + 1,
                                  ResourceManager_GetUnit(unit_parent->GetUnitType()).GetSingularName().data(),
                                  unit_parent->unit_id, unit_parent->grid_x + 1, unit_parent->grid_y + 1);

                            if (unit_to_activate->GetOrder() == ORDER_IDLE &&
                                (unit_to_activate->flags & MOBILE_AIR_UNIT) &&
                                !UnitsManager_IsAircraftReadyToLeave(unit_to_activate.Get())) {
                                AILOG_LOG(log, "No speed left, waiting for the next turn.");

                                return;
                            }

                            if (unit_to_activate->GetOrder() != ORDER_IDLE || unit_parent->GetOrder() == ORDER_BUILD ||
                                unit_parent->GetOrder() == ORDER_AWAIT) {
                                Point position(unit_parent->grid_x - 1, unit_parent->grid_y);
                                int32_t unit_size;

                                if (unit_parent->flags & BUILDING) {
                                    unit_size = 2;

                                } else {
                                    unit_size = 1;
                                }

                                position.y += unit_size;

                                for (int32_t direction = 0; direction < 8; direction += 2) {
                                    for (int32_t range = 0; range < unit_size + 1; ++range) {
                                        position += DIRECTION_OFFSETS[direction];

                                        if (Access_IsAccessible(unit_to_activate->GetUnitType(), m_team, position.x,
                                                                position.y, AccessModifier_SameClassBlocks)) {
                                            AILOG_LOG(log, "Open square: [{},{}].", position.x + 1, position.y + 1);

                                            switch (unit_to_activate->GetOrder()) {
                                                case ORDER_BUILD: {
                                                    unit_to_activate->move_to_grid_x = position.x;
                                                    unit_to_activate->move_to_grid_y = position.y;

                                                    UnitsManager_SetNewOrder(unit_to_activate.Get(), ORDER_ACTIVATE,
                                                                             ORDER_STATE_IN_TRANSITION);
                                                } break;

                                                case ORDER_IDLE: {
                                                    unit_parent->move_to_grid_x = position.x;
                                                    unit_parent->move_to_grid_y = position.y;

                                                    unit_parent->SetParent(unit_to_activate.Get());

                                                    UnitsManager_SetNewOrder(unit_parent.Get(), ORDER_ACTIVATE,
                                                                             ORDER_STATE_EXECUTING_ORDER);

                                                } break;

                                                case ORDER_AWAIT: {
                                                    unit_to_activate->move_to_grid_x = position.x;
                                                    unit_to_activate->move_to_grid_y = position.y;

                                                    UnitsManager_SetNewOrder(unit_to_activate.Get(), ORDER_MOVE,
                                                                             ORDER_STATE_INIT);
                                                } break;
                                            }

                                            AILOG_LOG(log, "Unit order {} state {}.",
                                                      UnitsManager_Orders[unit_to_activate->GetOrder()],
                                                      static_cast<int>(unit_to_activate->GetOrderState()));

                                            /* stop tracking any zone clearing that was requested earlier so that
                                             * the next pass evaluates the situation from scratch
                                             */
                                            zone = nullptr;

                                            return;
                                        }
                                    }
                                }

                                /* request to clear out at least one friendly unit */
                                for (int32_t direction = 0; direction < 8; direction += 2) {
                                    for (int32_t range = 0; range < unit_size + 1; ++range) {
                                        position += DIRECTION_OFFSETS[direction];

                                        if (Access_IsAccessible(unit_to_activate->GetUnitType(), m_team, position.x,
                                                                position.y, AccessModifier_EnemySameClassBlocks)) {
                                            if (zone == nullptr) {
                                                zone = new (std::nothrow) Zone(unit_to_activate.Get(), this);

                                                AiPlayer_Teams[m_team].ClearZone(zone.Get());
                                            }

                                            if (zone->points.Find(&position) == -1) {
                                                AILOG_LOG(log, "Clearing square: [{},{}].", position.x + 1,
                                                          position.y + 1);
                                                zone->Add(&position);
                                            }
                                        }
                                    }
                                }

                            } else {
                                AILOG_LOG(log, "{} is not ready for orders.",
                                          ResourceManager_GetUnit(unit_parent->GetUnitType()).GetSingularName().data());
                            }
                        }
                    }
                }
            }
        }
    }
}

bool TaskActivate::IsUnitTransferable(UnitInfo& unit) { return unit_to_activate != unit; }

std::string TaskActivate::WriteStatusLog() const {
    if (unit_to_activate && unit_parent) {
        return std::format("Activate {} {} at [{},{}] from {} {} at [{},{}].",
                           ResourceManager_GetUnit(unit_to_activate->GetUnitType()).GetSingularName().data(),
                           unit_to_activate->unit_id, unit_to_activate->grid_x + 1, unit_to_activate->grid_y + 1,
                           ResourceManager_GetUnit(unit_parent->GetUnitType()).GetSingularName().data(),
                           unit_parent->unit_id, unit_parent->grid_x + 1, unit_parent->grid_y + 1);
    } else {
        return "Activate unit.";
    }
}

Rect* TaskActivate::GetBounds(Rect* bounds) {
    if (unit_to_activate != nullptr) {
        if (unit_to_activate->GetParent()) {
            unit_to_activate->GetParent()->GetBounds(bounds);

        } else {
            unit_to_activate->GetBounds(bounds);
        }
    }

    return bounds;
}

uint8_t TaskActivate::GetType() const { return TaskType_TaskActivate; }

void TaskActivate::AddUnit(UnitInfo& unit) {
    if (unit_to_activate == &unit) {
        Task_RemindMoveFinished(unit_to_activate.Get(), true);
    }
}

void TaskActivate::Init() {
    unit_to_activate->AddTask(this);
    Activate();
}

void TaskActivate::EndTurn() {
    if (unit_to_activate != nullptr) {
        Execute(*unit_to_activate);
    }
}

bool TaskActivate::Execute(UnitInfo& unit) {
    bool result;

    if (unit_to_activate != nullptr && unit_to_activate == unit) {
        if (TaskActivate_IsComplete(&*unit_to_activate, &*unit_parent)) {
            SmartPointer<Task> task(this);

            AILOG(log, "Completed activation of {} {}.",
                  ResourceManager_GetUnit(unit_to_activate->GetUnitType()).GetSingularName().data(),
                  unit_to_activate->unit_id);

            unit_to_activate->RemoveTask(this);

            if (m_parent->GetType() == TaskType_TaskCreateUnit) {
                m_parent->AddUnit(*unit_to_activate);
            }

            if (!unit_to_activate->GetTask()) {
                TaskManager.ClearUnitTasksAndRemindAvailable(unit_to_activate.Get());
            }

            unit_to_activate = nullptr;
            unit_parent = nullptr;

            TaskManager.RemoveTask(*this);

            result = false;

            return result;
        }

        Activate();

        result = true;

    } else {
        result = false;
    }

    return result;
}

void TaskActivate::RemoveSelf() {
    if (unit_to_activate != nullptr) {
        unit_to_activate->RemoveTask(this);
    }

    unit_to_activate = nullptr;
    unit_parent = nullptr;
    m_parent = nullptr;
    zone = nullptr;

    TaskManager.RemoveTask(*this);
}

void TaskActivate::RemoveUnit(UnitInfo& unit) {
    if (unit_to_activate == unit) {
        AILOG(log, "Removing {} from Activate Unit.",
              ResourceManager_GetUnit(unit_to_activate->GetUnitType()).GetSingularName().data());

        unit_to_activate = nullptr;
        zone = nullptr;
        m_parent = nullptr;
        unit_parent = nullptr;

        TaskManager.RemoveTask(*this);
    }
}

void TaskActivate::EventZoneCleared(Zone* zone_, bool status) {
    if (zone == zone_) {
        zone = nullptr;
        Activate();
    }
}

const UnitInfo* TaskActivate::GetContainer() const noexcept { return unit_parent.Get(); }

const UnitInfo* TaskActivate::GetPayload() const noexcept { return unit_to_activate.Get(); }
