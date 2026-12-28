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

#include "taskobtainunits.hpp"

#include <algorithm>

#include "access.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "task_manager.hpp"
#include "taskcreatebuilding.hpp"
#include "taskcreateunit.hpp"
#include "taskmanagebuildings.hpp"
#include "taskstealthoperation.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

TaskObtainUnits::TaskObtainUnits(Task* task, Point point)
    : Task(task->GetTeam(), task, task->GetPriority()), point(point), init(true), reinit(true) {}

TaskObtainUnits::~TaskObtainUnits() {}

uint32_t TaskObtainUnits::CountInstancesOfUnitType(ResourceID unit_type) {
    uint32_t count = 0;

    for (uint32_t i = 0; i < units->GetCount(); ++i) {
        if (*units[i] == unit_type) {
            ++count;
        }
    }

    return count;
}

std::vector<ResourceID> TaskObtainUnits::GetUnitTypes() const {
    std::vector<ResourceID> result;

    for (uint32_t i = 0; i < units->GetCount(); ++i) {
        result.push_back(*units[i]);
    }

    return result;
}

/* The order that asks for its factory with the request, none for any other request.
 */
TaskCreateUnit* TaskObtainUnits::GetOrder() const {
    TaskCreateUnit* result = nullptr;

    if (m_parent && m_parent->GetType() == TaskType_TaskCreateUnit) {
        result = dynamic_cast<TaskCreateUnit*>(m_parent.Get());
    }

    return result;
}

ResourceID TaskObtainUnits::GetServedType(const UnitInfo& unit) {
    TaskCreateUnit* const order = GetOrder();
    ResourceID result = INVALID_ID;

    if (order) {
        const std::vector<ResourceID>& factory_types = order->GetFactoryTypes();

        if (units->GetCount() &&
            std::find(factory_types.begin(), factory_types.end(), unit.GetUnitType()) != factory_types.end()) {
            result = *units[0];
        }

    } else if (CountInstancesOfUnitType(unit.GetUnitType())) {
        result = unit.GetUnitType();
    }

    return result;
}

bool TaskObtainUnits::IsCandidate(UnitInfo* unit, uint16_t team, uint16_t priority, bool mode, Task* taker) {
    bool result;

    if (team != unit->team || unit->hits <= 0 || unit->IsDisabled() || unit->IsBuildSuspended()) {
        result = false;

    } else if (unit->GetOrder() != ORDER_AWAIT &&
               (unit->GetOrder() != ORDER_MOVE || unit->GetOrderState() != ORDER_STATE_EXECUTING_ORDER) &&
               (unit->GetOrder() != ORDER_MOVE_TO_UNIT || unit->GetOrderState() != ORDER_STATE_EXECUTING_ORDER) &&
               (unit->GetOrder() != ORDER_MOVE_TO_ATTACK || unit->GetOrderState() != ORDER_STATE_EXECUTING_ORDER)) {
        result = false;

    } else if (mode) {
        result = unit->GetTask() == nullptr;

    } else {
        result = Task_IsUnitReleased(unit, priority, taker);
    }

    return result;
}

/* The team's unit of the type that the request takes, the one nearest to the site. None while a builder of the team
 * that is still at work is the better choice, so that the request waits for it.
 */
UnitInfo* TaskObtainUnits::FindUnit(ResourceID unit_type, bool mode) {
    SmartList<UnitInfo>* list;
    int32_t speed{0};
    int32_t best_speed{0};
    UnitInfo* selected_unit{nullptr};
    bool is_unit_available{false};

    if (ResourceManager_GetUnit(unit_type).GetFlags() & STATIONARY) {
        list = &UnitsManager_StationaryUnits;

    } else if (ResourceManager_GetUnit(unit_type).GetFlags() & MOBILE_AIR_UNIT) {
        list = &UnitsManager_MobileAirUnits;

    } else {
        list = &UnitsManager_MobileLandSeaUnits;
    }

    AILOG(log, "Obtain Unit: Find {} ", ResourceManager_GetUnit(unit_type).GetId());

    for (auto unit = list->Begin(), unit_end = list->End(); unit != unit_end; ++unit) {
        if ((*unit).team == m_team && (*unit).GetUnitType() == unit_type) {
            if ((*unit).GetOrder() == ORDER_BUILD && !(*unit).IsHeldByDisable() &&
                ((*unit).flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT))) {
                speed = (*unit).build_time * (*unit).GetBaseValues()->GetAttribute(ATTRIB_SPEED) +
                        Access_GetApproximateDistance(point.x - (*unit).grid_x, point.y - (*unit).grid_y);

                if ((selected_unit == nullptr || (best_speed > speed)) && IsUnitTaken(*unit)) {
                    is_unit_available = false;
                    selected_unit = unit->Get();
                    best_speed = speed;
                }

            } else {
                if (IsCandidate(unit->Get(), m_team, GetPriority(), mode, this) && IsUnitTaken(*unit)) {
                    speed = Access_GetApproximateDistance(point.x - (*unit).grid_x, point.y - (*unit).grid_y);

                    if (selected_unit == nullptr || (best_speed > speed)) {
                        is_unit_available = true;
                        selected_unit = unit->Get();
                        best_speed = speed;
                    }
                }
            }
        }
    }

    if (selected_unit) {
        if (!is_unit_available) {
            AILOG_LOG(log, "{} at [{},{}] has {} turns left to build",
                      ResourceManager_GetUnit(selected_unit->GetUnitType()).GetId(), selected_unit->grid_x + 1,
                      selected_unit->grid_y + 1, selected_unit->build_time);

            selected_unit = nullptr;

        } else {
            AILOG_LOG(log, "found.");
        }

    } else {
        AILOG_LOG(log, "not found.");
    }

    return selected_unit;
}

/* A unit for the type in the list: one of the type, and for an order a factory of the first of its factory types that
 * has one for it.
 */
UnitInfo* TaskObtainUnits::FindServingUnit(ResourceID unit_type) {
    TaskCreateUnit* const order = GetOrder();
    UnitInfo* result = nullptr;

    if (order) {
        const std::vector<ResourceID>& factory_types = order->GetFactoryTypes();

        for (size_t i = 0; i < factory_types.size() && !result; ++i) {
            result = FindUnit(factory_types[i], false);
        }

    } else {
        result = FindUnit(unit_type, false);
    }

    return result;
}

/* The site the units are wanted at.
 */
Point TaskObtainUnits::GetSite() const { return point; }

bool TaskObtainUnits::IsUnitTaken(UnitInfo& unit) {
    TaskCreateUnit* const order = GetOrder();
    Task* const request = order ? order->GetParent() : this;
    Task* const requester = request ? request->GetParent() : nullptr;
    bool result = true;

    if (order && (unit.flags & STATIONARY)) {
        result = order->IsStartable(unit);

    } else if (m_parent && m_parent->GetType() == TaskType_TaskCreateBuilding) {
        result = dynamic_cast<TaskCreateBuilding*>(m_parent.Get())->IsBuilderTaken(unit);

    } else if (m_parent &&
               (m_parent->GetType() == TaskType_TaskDefenseReserve || m_parent->GetType() == TaskType_TaskKillUnit ||
                m_parent->GetType() == TaskType_TaskAttack)) {
        result = m_parent->IsUnitUsable(unit);
    }

    if (result && requester && requester->GetType() == TaskType_TaskStealthOperation) {
        result = dynamic_cast<TaskStealthOperation*>(requester)->IsUnitTaken(unit);
    }

    return result;
}

uint16_t TaskObtainUnits::GetPriority() const {
    uint16_t flags;

    if (m_parent != nullptr) {
        flags = m_parent->GetPriority();
    } else {
        flags = TASK_PRIORITY_MOVE;
    }

    return flags;
}

std::string TaskObtainUnits::WriteStatusLog() const {
    std::string result = "Obtain units: ";

    if (units->GetCount() == 0) {
        result += "(finished)";
    }

    for (uint32_t i = 0; i < units->GetCount() && i < 3; ++i) {
        result += ResourceManager_GetUnit(*units[i]).GetId();
        if ((i + 1) < units->GetCount() && i < 2) {
            result += ", ";
        }
    }

    if (units->GetCount() > 3) {
        result += "...";
    }

    return result;
}

uint8_t TaskObtainUnits::GetType() const { return TaskType_TaskObtainUnits; }

bool TaskObtainUnits::IsNeeded() {
    bool result;

    if (units->GetCount() > 0 && m_parent != nullptr) {
        result = m_parent->IsNeeded();
    } else {
        result = false;
    }

    return result;
}

void TaskObtainUnits::AddUnit(UnitInfo& unit) {
    const ResourceID served_type = GetServedType(unit);

    AILOG(log, "Obtain Units: Add {} {}.", ResourceManager_GetUnit(unit.GetUnitType()).GetId(), unit.unit_id);

    if (served_type != INVALID_ID) {
        units->Remove(static_cast<uint32_t>(units->Find(&served_type)));
        m_parent->AddUnit(unit);

        if (units->GetCount() == 0) {
            if (m_parent != nullptr) {
                m_parent->ChildComplete(this);
            }

            m_parent = nullptr;
            TaskManager.RemoveTask(*this);
        }
    }
}

void TaskObtainUnits::Init() {
    if (reinit) {
        RemindTurnEnd(true);

        init = true;
        reinit = false;
    }
}

void TaskObtainUnits::BeginTurn() {
    AILOG(log, "Obtain Unit: Begin Turn");

    reinit = true;
    EndTurn();
}

void TaskObtainUnits::EndTurn() {
    if (m_parent == nullptr || !m_parent->IsNeeded()) {
        units.Clear();
    }

    if (init) {
        for (int32_t i = units.GetCount() - 1; i >= 0; --i) {
            UnitInfo* unit = FindServingUnit(*units[i]);

            if (unit) {
                Task* task;

                units.Remove(i);
                task = unit->GetTask();

                if (task) {
                    unit->RemoveTasks();

                    if (unit->GetOrder() != ORDER_AWAIT) {
                        UnitsManager_SetNewOrder(unit, ORDER_REQUEST_COMMAND, ORDER_AWAIT, ORDER_STATE_CLEAR_PATH);
                    }
                }

                m_parent->AddUnit(*unit);
            }
        }

        bool IsUnitTypeRequested[UNIT_END];

        memset(IsUnitTypeRequested, false, sizeof(IsUnitTypeRequested));

        for (uint32_t i = 0; i < units.GetCount(); ++i) {
            if (ResourceManager_GetUnit(*units[i]).GetFlags() & STATIONARY) {
                RequestBuilding(*units[i]);
            } else if (*units[i] == CONSTRCT || *units[i] == ENGINEER) {
                TaskManager.CreateUnit(*units[i], m_team, point, this);
            } else if (!IsUnitTypeRequested[*units[i]]) {
                IsUnitTypeRequested[*units[i]] = true;

                RequestUnits(*units[i], m_team, CountInstancesOfUnitType(*units[i]), point);
            }
        }

        init = false;
    }

    if (!units.GetCount()) {
        if (m_parent != nullptr) {
            m_parent->ChildComplete(this);
        }

        m_parent = nullptr;
        TaskManager.RemoveTask(*this);
    }
}

// once the units are requested, the end turn only drops a request that is no longer needed
bool TaskObtainUnits::IsEndTurnNeeded() {
    return init || !units.GetCount() || m_parent == nullptr || !m_parent->IsNeeded();
}

/* Asks for one more building of the type. An order asks for the first of its factory types, but not while the team
 * lacks that type and has another that can start the order, and not once the building manager plans the factories.
 */
void TaskObtainUnits::RequestBuilding(ResourceID unit_type) {
    TaskCreateUnit* const order = GetOrder();
    ResourceID building_type = unit_type;

    if (order) {
        const std::vector<ResourceID>& factory_types = order->GetFactoryTypes();

        building_type = factory_types.front();

        if (dynamic_cast<TaskManageBuildings*>(AiPlayer_Teams[m_team].FindManager(point))->PlansFactories()) {
            building_type = INVALID_ID;

        } else if (!TaskManager.HasFactory(m_team, {building_type}) && TaskManager.HasFactory(m_team, factory_types)) {
            AILOG(log, "Obtain Unit: no {} is built for the {}, another factory of the team can start it.",
                  ResourceManager_GetUnit(building_type).GetId(),
                  ResourceManager_GetUnit(order->GetUnitType()).GetId());

            building_type = INVALID_ID;
        }
    }

    if (building_type != INVALID_ID) {
        TaskManager.CreateBuilding(building_type, m_team, point, this);
    }
}

/* The units of the type that the request ordered and still waits for.
 */
int32_t TaskObtainUnits::CountOrderedUnits(ResourceID unit_type) {
    auto& tasks = TaskManager.GetTaskList();
    int32_t result = 0;

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetType() == TaskType_TaskCreateUnit && (*it).GetParent() == this &&
            dynamic_cast<TaskCreateUnit*>(it->Get())->GetUnitType() == unit_type) {
            ++result;
        }
    }

    return result;
}

/* Orders the units of the type that the request wants and has not ordered yet, as far as the materials pay for them.
 */
void TaskObtainUnits::RequestUnits(ResourceID unit_type, uint16_t team, int32_t requested_amount, Point site) {
    const uint16_t task_priority = GetPriority();
    const int32_t ordered_amount = CountOrderedUnits(unit_type);

    AILOG(log, "Task: Request {}, team {}, amount {}, requester {}, root {}.",
          ResourceManager_GetUnit(unit_type).GetId(), team, requested_amount,
          m_parent ? Task_GetName(m_parent.Get()) : std::string_view("none"),
          m_parent ? Task_GetName(Task_GetRoot(m_parent.Get())) : std::string_view("none"));

    if (ordered_amount > 0) {
        AILOG_LOG(log, "{} ordered already.", ordered_amount);
    }

    if (Task_EstimateTurnsTillMissionEnd() >=
        UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], unit_type)->GetAttribute(ATTRIB_TURNS)) {
        const std::vector<ResourceID> factory_types =
            FindFactoryTypes(unit_type, AiPlayer_Teams[team].GetBuilderType(unit_type), this);

        for (int32_t i = ordered_amount;
             i < requested_amount && TaskManager.IsOrderPaid(unit_type, factory_types, team, task_priority); ++i) {
            SmartPointer<TaskCreateUnit> create_unit_task(new (std::nothrow) TaskCreateUnit(unit_type, this, site));

            TaskManager.AppendTask(*create_unit_task);
        }
    }
}

void TaskObtainUnits::RemoveSelf() {
    AILOG(log, "Obtain Unit: Parent Complete");

    units.Clear();
    m_parent = nullptr;
    TaskManager.RemoveTask(*this);
}

/* The requester's need picks the type, and the request then waits for the type picked in place of the ordered one. None
 * when the request no longer waits for a unit of the ordered type.
 */
ResourceID TaskObtainUnits::ChooseUnitType(ResourceID unit_type, ResourceID builder_type, const Task* child) {
    const int64_t index = units->Find(&unit_type);
    ResourceID result = INVALID_ID;

    if (index >= 0 && m_parent) {
        result = m_parent->ChooseUnitType(unit_type, builder_type, this);

        if (result != unit_type && result != INVALID_ID) {
            units.Remove(static_cast<uint32_t>(index));
            units.PushBack(&result);
        }
    }

    return result;
}

std::vector<ResourceID> TaskObtainUnits::FindFactoryTypes(ResourceID unit_type, ResourceID builder_type,
                                                          const Task* child) {
    return m_parent ? m_parent->FindFactoryTypes(unit_type, builder_type, this)
                    : Task::FindFactoryTypes(unit_type, builder_type, child);
}

void TaskObtainUnits::DropUnitType(ResourceID unit_type) {
    const int64_t index = units->Find(&unit_type);

    if (index >= 0) {
        units.Remove(static_cast<uint32_t>(index));

        if (!units.GetCount()) {
            RemindTurnEnd();
        }
    }
}

void TaskObtainUnits::AddUnit(ResourceID unit_type) {
    SDL_assert(unit_type != INVALID_ID);

    units.PushBack(&unit_type);
}
