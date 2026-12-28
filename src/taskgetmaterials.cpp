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

#include "taskgetmaterials.hpp"

#include <algorithm>
#include <format>

#include "access.hpp"
#include "ailog.hpp"
#include "complex.hpp"
#include "game_manager.hpp"
#include "order_gate.hpp"
#include "task_manager.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

TaskGetMaterials::TaskGetMaterials(Task* task, UnitInfo* unit, uint16_t materials_needed_)
    : TaskGetResource(task, *unit), materials_needed(materials_needed_) {}

TaskGetMaterials::~TaskGetMaterials() {}

uint16_t TaskGetMaterials::GetPriority() const {
    uint16_t result;

    if (m_parent) {
        result = m_parent->GetPriority();

    } else {
        result = m_base_priority;
    }

    return result;
}

std::string TaskGetMaterials::WriteStatusLog() const {
    std::string result = std::format("Get {} Materials", materials_needed);

    if (requestor) {
        if (requestor->storage < materials_needed) {
            result += std::format(": {} on hand, ", requestor->storage);

            if (source) {
                int32_t remaining_demand = materials_needed - requestor->storage;

                if (remaining_demand > source->storage) {
                    remaining_demand = source->storage;
                }

                result += std::format("get {} from ", remaining_demand);
                result += ResourceManager_GetUnit(source->GetUnitType()).GetId();

            } else {
                result += "waiting for source.";
            }

        } else {
            result += ": already on hand.";
        }

    } else {
        result += ": finished.";
    }

    return result;
}

uint8_t TaskGetMaterials::GetType() const { return TaskType_TaskGetMaterials; }

void TaskGetMaterials::EndTurn() {
    if (requestor) {
        if (materials_needed > requestor->storage) {
            if (source && requestor->GetTask() == this && source->storage <= 0) {
                ReleaseSource();
            }

            TaskGetResource::EndTurn();

        } else {
            EventCargoTransfer(*requestor);
        }

    } else {
        ReleaseSource();

        m_parent = nullptr;

        TaskManager.RemoveTask(*this);
    }
}

void TaskGetMaterials::EventCargoTransfer(UnitInfo& unit) {
    AILOG(log, "Task Get Materials: Transfer Finished.");

    if (requestor == unit) {
        SmartPointer<Task> get_materials_task = this;

        if (requestor->storage >= materials_needed) {
            requestor->RemoveTask(this);
            m_parent = nullptr;
            requestor = nullptr;
        }

        ReleaseSource();

        if (!requestor) {
            m_parent = nullptr;

            TaskManager.RemoveTask(*this);
        }
    }
}

/* Orders what is needed from the source, and more as long as that leaves the source half of what it holds. A full
 * complex fills the unit up.
 */
void TaskGetMaterials::DoTransfer() {
    AILOG(log, "Task Get Materials: DoTransfer.");

    if (source->GetOrder() != ORDER_TRANSFER) {
        const int32_t demand = materials_needed - requestor->storage;
        const int32_t room = requestor->GetBaseValues()->GetAttribute(ATTRIB_STORAGE) - requestor->storage;
        int32_t stock = source->storage;
        bool is_complex_full = false;

        if (source->flags & STATIONARY) {
            Cargo materials;
            Cargo capacity;

            source->GetComplex()->GetCargoInfo(materials, capacity);

            stock = materials.raw;
            is_complex_full = materials.raw == capacity.raw;
        }

        const int32_t amount = std::min(stock, is_complex_full ? room : std::max(demand, std::min(room, stock / 2)));

        // a refused source is let go, so that the task can choose another one
        if (amount > 0 &&
            !OrderGate_AdmitRequest(source.Get(), ORDER_REQUEST_COMMAND, ORDER_TRANSFER, ORDER_STATE_INIT)) {
            AILOG_LOG(log, "{} at [{},{}] takes no transfer order.",
                      ResourceManager_GetUnit(source->GetUnitType()).GetId(), source->grid_x + 1, source->grid_y + 1);

            ReleaseSource();

        } else if (amount > 0 && !UnitsManager_IsValidPartner(source.Get(), requestor.Get(), ORDER_TRANSFER)) {
            AILOG_LOG(log, "{} at [{},{}] is no valid partner.",
                      ResourceManager_GetUnit(requestor->GetUnitType()).GetId(), requestor->grid_x + 1,
                      requestor->grid_y + 1);

            ReleaseSource();

        } else if (amount > 0) {
            source->transfer_cargo = amount;

            SDL_assert(GameManager_IsActiveTurn(m_team));

            AILOG_LOG(log, "Order {} materials from {} at [{},{}] for {} at [{},{}] holding {} materials.",
                      source->transfer_cargo, ResourceManager_GetUnit(source->GetUnitType()).GetId(),
                      source->grid_x + 1, source->grid_y + 1, ResourceManager_GetUnit(requestor->GetUnitType()).GetId(),
                      requestor->grid_x + 1, requestor->grid_y + 1, requestor->storage);

            UnitsManager_SetNewOrder(source.Get(), ORDER_REQUEST_COMMAND, ORDER_TRANSFER, ORDER_STATE_INIT,
                                     {.parent = requestor.Get()});

        } else {
            AILOG_LOG(log, "No materials to order from {} at [{},{}] for {} at [{},{}] holding {} materials.",
                      ResourceManager_GetUnit(source->GetUnitType()).GetId(), source->grid_x + 1, source->grid_y + 1,
                      ResourceManager_GetUnit(requestor->GetUnitType()).GetId(), requestor->grid_x + 1,
                      requestor->grid_y + 1, requestor->storage);

            ReleaseSource();
        }

    } else {
        AILOG_LOG(log, "Transfer delayed - unit's orders are TRANSFER.");
    }
}

UnitInfo* TaskGetMaterials::FindBuilding() {
    UnitInfo* building{nullptr};
    int32_t minimum_distance{INT32_MAX};
    AILOG(log, "Task Get Materials: Find Building.");

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team && (*it).storage > 0 && (*it).hits > 0 && !(*it).IsDisabled() &&
            ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType() == Unit::CargoType::CARGO_TYPE_RAW) {
            UnitInfo* candidate_building = FindClosestBuilding((*it).GetComplex());

            const int32_t distance = Access_GetApproximateDistance(candidate_building, requestor.Get());

            if (!building || distance < minimum_distance) {
                minimum_distance = distance;
                building = candidate_building;
                source = *it;
            }
        }
    }

    return building;
}

void TaskGetMaterials::FindTruck() {
    UnitInfo* truck{nullptr};
    int32_t minimum_distance{INT32_MAX};
    AILOG(log, "Task Get Materials: Find Truck.");

    for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
         it != it_end; ++it) {
        if ((*it).team == m_team &&
            ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType() == Unit::CargoType::CARGO_TYPE_RAW &&
            (*it).storage > 0 && (*it).hits > 0 &&
            ((*it).GetOrder() == ORDER_AWAIT || ((*it).GetOrder() == ORDER_MOVE && (*it).speed == 0)) &&
            requestor != *it) {
            Task* const task = (*it).GetTask();
            const bool is_later_request =
                task && task->GetType() == TaskType_TaskGetMaterials && task->GetId() > this->GetId();

            if (Task_IsUnitReleased(it->Get(), m_base_priority, this, is_later_request)) {
                const int32_t distance = Access_GetApproximateDistance(it->Get(), requestor.Get());

                if (!truck || distance < minimum_distance) {
                    minimum_distance = distance;
                    truck = it->Get();
                }
            }
        }
    }

    supplier = truck;
}
