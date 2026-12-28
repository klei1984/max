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

#include "taskexplore.hpp"

#include "access.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "builder.hpp"
#include "resource_manager.hpp"
#include "task_manager.hpp"
#include "taskobtainunits.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "world.hpp"

/* Land units explore land, ships water and aircraft every surface.
 */
static uint32_t TaskExplore_GetSurfaces(uint32_t unit_flags) {
    uint32_t result = SURFACE_TYPE_NONE;

    if (unit_flags & MOBILE_AIR_UNIT) {
        result = SURFACE_TYPE_LAND | SURFACE_TYPE_WATER | SURFACE_TYPE_COAST;

    } else {
        if (unit_flags & MOBILE_LAND_UNIT) {
            result |= SURFACE_TYPE_LAND;
        }

        if (unit_flags & MOBILE_SEA_UNIT) {
            result |= SURFACE_TYPE_WATER;
        }
    }

    return result;
}

TaskExplore::TaskExplore(uint16_t team_, Point point_)
    : TaskAbstractSearch(team_, nullptr, TASK_PRIORITY_EXPLORE, point_), home(point_) {
    memset(explore_types, 0, sizeof(explore_types));

    explore_types[SCOUT] = true;
    explore_types[AWAC] = Builder_IsBuildable(m_team, AWAC);

    memcpy(obtain_requests, explore_types, sizeof(obtain_requests));
}

bool TaskExplore::HasShipyard() const {
    bool result = false;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
         it != it_end && !result; ++it) {
        result = (*it).team == m_team && (*it).GetUnitType() == SHIPYARD;
    }

    return result;
}

/* The task's unit types that explore one of the surfaces, with Fast Boats where the team has a Shipyard.
 */
void TaskExplore::RequestTypes(uint32_t surfaces) {
    memcpy(obtain_requests, explore_types, sizeof(obtain_requests));

    obtain_requests[FASTBOAT] = Builder_IsBuildable(m_team, FASTBOAT) && HasShipyard();

    for (int32_t unit_type = 0; unit_type < UNIT_END; ++unit_type) {
        if (obtain_requests[unit_type] &&
            !(TaskExplore_GetSurfaces(ResourceManager_GetUnit(static_cast<ResourceID>(unit_type)).GetFlags()) &
              surfaces)) {
            obtain_requests[unit_type] = false;
        }
    }
}

/* A search for an enemy team takes the task's unit types back at each turn start and heads for the newest lost contact.
 * Otherwise a kill zone edge not seen since its newest loss takes back the types that explore its surfaces, and the
 * task heads for the open edge nearest home. Without either a type stays dropped once it found nothing.
 */
void TaskExplore::BeginTurn() {
    AiPlayer& player = AiPlayer_Teams[m_team];
    Point recon_point;
    uint32_t recon_surfaces;

    if (player.IsSearching()) {
        RequestTypes(SURFACE_TYPE_LAND | SURFACE_TYPE_WATER | SURFACE_TYPE_COAST);

        point = player.GetSearchPoint(home);

    } else if (player.FindReconPoint(home, recon_point, recon_surfaces)) {
        RequestTypes(recon_surfaces);

        point = recon_point;

        AILOG(log, "Explore: kill zone edge at [{},{}].", point.x + 1, point.y + 1);

    } else {
        point = home;
    }

    TaskAbstractSearch::BeginTurn();
}

TaskExplore::~TaskExplore() {}

bool TaskExplore::IsUnitUsable(UnitInfo& unit) {
    bool result;

    if (obtain_requests[unit.GetUnitType()]) {
        int32_t unit_count = 0;

        AILOG(log, "Can explore task use {}?", ResourceManager_GetUnit(unit.GetUnitType()).GetId());

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            if ((*it).GetUnitType() == unit.GetUnitType()) {
                ++unit_count;
            }
        }

        AILOG_LOG(log, "Task has {} {}", unit_count, ResourceManager_GetUnit(unit.GetUnitType()).GetId());

        if (unit.GetUnitType() == SCOUT || unit.GetUnitType() == FASTBOAT) {
            result = unit_count < 3;

        } else {
            result = unit_count == 0;
        }

    } else {
        result = false;
    }

    return result;
}

std::string TaskExplore::WriteStatusLog() const { return "Explore map."; }

uint8_t TaskExplore::GetType() const { return TaskType_TaskExplore; }

bool TaskExplore::Execute(UnitInfo& unit) {
    bool result;

    if (unit.IsReadyForOrders(this) && unit.speed) {
        AILOG(log, "Explore: Move Finished");

        FindDestination(unit, unit.GetBaseValues()->GetAttribute(ATTRIB_SCAN));

        result = true;

    } else {
        result = false;
    }

    return result;
}

void TaskExplore::OnUnitReleased(UnitInfo& unit) {
    obtain_requests[unit.GetUnitType()] = false;

    TaskManager.ClearUnitTasksAndRemindAvailable(&unit);
}

bool TaskExplore::IsVisited(UnitInfo& unit, Point point) {
    const uint32_t surfaces = TaskExplore_GetSurfaces(unit.flags);
    bool result;

    if (ResourceManager_GetActiveWorld()->GetSurfaceType(point.x, point.y) & surfaces) {
        result = AiPlayer_Teams[m_team].IsSearched(point, surfaces);

    } else {
        result = true;
    }

    return result;
}

void TaskExplore::ObtainUnit() {
    SmartPointer<TaskObtainUnits> obtain_units_task = new (std::nothrow) TaskObtainUnits(this, point);

    if (obtain_requests[SCOUT]) {
        obtain_units_task->AddUnit(SCOUT);
    }

    if (obtain_requests[AWAC]) {
        obtain_units_task->AddUnit(AWAC);
    }

    if (obtain_requests[FASTBOAT]) {
        obtain_units_task->AddUnit(FASTBOAT);
    }

    TaskManager.AppendTask(*obtain_units_task);
}
