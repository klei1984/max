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

#include "taskdefensereserve.hpp"

#include <algorithm>
#include <vector>

#include "access.hpp"
#include "aiattack.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "resource_manager.hpp"
#include "task_manager.hpp"
#include "taskactivate.hpp"
#include "taskmove.hpp"
#include "taskmovehome.hpp"
#include "units_manager.hpp"

enum {
    DEFENSE_TYPE_BASIC_LAND,
    DEFENSE_TYPE_ADVANCED_LAND,
    DEFENSE_TYPE_LAND_ANTIAIR,
    DEFENSE_TYPE_LAND_STEALTH,
    DEFENSE_TYPE_SEA_STEALTH,
    DEFENSE_TYPE_BASIC_SEA,
    DEFENSE_TYPE_ADVANCED_SEA,
    DEFENSE_TYPE_SEA_ANTIAIR,
};

/* The kinds of threats to an area.
 */
enum : uint32_t {
    DEFENSE_THREAT_LAND = 0x1,
    DEFENSE_THREAT_SEA = 0x2,
    DEFENSE_THREAT_AIR = 0x4,
    DEFENSE_THREAT_LAND_STEALTH = 0x8,
    DEFENSE_THREAT_SEA_STEALTH = 0x10,
};

/* The kind of threats that each manager fights.
 */
static constexpr uint32_t TaskDefenseReserve_Threats[] = {
    DEFENSE_THREAT_LAND,        DEFENSE_THREAT_LAND, DEFENSE_THREAT_AIR, DEFENSE_THREAT_LAND_STEALTH,
    DEFENSE_THREAT_SEA_STEALTH, DEFENSE_THREAT_SEA,  DEFENSE_THREAT_SEA, DEFENSE_THREAT_AIR,
};

/* The managers order units in this order, so the anti-air managers get the factories first.
 */
static constexpr int32_t TaskDefenseReserve_PlanningOrder[] = {
    DEFENSE_TYPE_LAND_ANTIAIR,  DEFENSE_TYPE_SEA_ANTIAIR, DEFENSE_TYPE_LAND_STEALTH, DEFENSE_TYPE_BASIC_LAND,
    DEFENSE_TYPE_ADVANCED_LAND, DEFENSE_TYPE_SEA_STEALTH, DEFENSE_TYPE_BASIC_SEA,    DEFENSE_TYPE_ADVANCED_SEA,
};

/* A mobile member on its way through the release test. The members of an area that are nearest to it are kept
 * first.
 */
struct DefenseReserveRank {
    int32_t manager;
    int32_t area_index;
    int32_t distance;
    uint32_t id;
    UnitInfo* unit;

    bool operator<(const DefenseReserveRank& other) const {
        if (manager != other.manager) {
            return manager < other.manager;
        }

        if (area_index != other.area_index) {
            return area_index < other.area_index;
        }

        if (distance != other.distance) {
            return distance < other.distance;
        }

        return id < other.id;
    }
};

/* A cell takes the distance, and the label if there are labels, of its neighbour when that neighbour is nearer to a
 * source.
 */
static void TaskDefenseReserve_Relax(std::vector<int32_t>& distances, std::vector<int32_t>* labels, int32_t index,
                                     int32_t neighbour, int32_t weight) {
    if (distances[neighbour] + weight < distances[index]) {
        distances[index] = distances[neighbour] + weight;

        if (labels) {
            (*labels)[index] = (*labels)[neighbour];
        }
    }
}

/* Distance from every cell of the map to the nearest source cell, 2 per step along an axis and 3 per diagonal step,
 * and the label of that source if there are labels.
 */
static void TaskDefenseReserve_PropagateDistances(std::vector<int32_t>& distances, std::vector<int32_t>* labels) {
    const int32_t width = ResourceManager_MapSize.x;
    const int32_t height = ResourceManager_MapSize.y;

    for (int32_t x = 0; x < width; ++x) {
        for (int32_t y = 0; y < height; ++y) {
            const int32_t index = x * height + y;

            if (y > 0) {
                TaskDefenseReserve_Relax(distances, labels, index, index - 1, 2);
            }

            if (x > 0) {
                TaskDefenseReserve_Relax(distances, labels, index, index - height, 2);

                if (y > 0) {
                    TaskDefenseReserve_Relax(distances, labels, index, index - height - 1, 3);
                }

                if (y < height - 1) {
                    TaskDefenseReserve_Relax(distances, labels, index, index - height + 1, 3);
                }
            }
        }
    }

    for (int32_t x = width - 1; x >= 0; --x) {
        for (int32_t y = height - 1; y >= 0; --y) {
            const int32_t index = x * height + y;

            if (y < height - 1) {
                TaskDefenseReserve_Relax(distances, labels, index, index + 1, 2);
            }

            if (x < width - 1) {
                TaskDefenseReserve_Relax(distances, labels, index, index + height, 2);

                if (y < height - 1) {
                    TaskDefenseReserve_Relax(distances, labels, index, index + height + 1, 3);
                }

                if (y > 0) {
                    TaskDefenseReserve_Relax(distances, labels, index, index + height - 1, 3);
                }
            }
        }
    }
}

/* The number of cells between a cell and a footprint along one axis, 0 inside it.
 */
static int32_t TaskDefenseReserve_GetGap(int32_t position, int32_t first, int32_t end) {
    return std::max(0, std::max(first - position, position - (end - 1)));
}

/* Whether two footprints lie within the given number of cells of each other.
 */
static bool TaskDefenseReserve_IsWithin(const Rect& a, const Rect& b, int32_t cells) {
    const int32_t dx = std::max(0, std::max(a.ulx, b.ulx) - (std::min(a.lrx, b.lrx) - 1));
    const int32_t dy = std::max(0, std::max(a.uly, b.uly) - (std::min(a.lry, b.lry) - 1));

    return dx * dx + dy * dy <= cells * cells;
}

/* The building that stands for the group of a building.
 */
static int32_t TaskDefenseReserve_FindRoot(std::vector<int32_t>& roots, int32_t index) {
    while (roots[index] != index) {
        roots[index] = roots[roots[index]];
        index = roots[index];
    }

    return index;
}

/* The area that an armed enemy record threatens: the nearest area, if the record's last known position is within its
 * reach of the area's buildings, else -1.
 */
static int32_t TaskDefenseReserve_GetThreatenedArea(SpottedUnit& spotted_unit, const std::vector<int32_t>& distances,
                                                    const std::vector<int32_t>& labels) {
    const Point position = spotted_unit.GetLastPosition();
    const int32_t index = position.x * ResourceManager_MapSize.y + position.y;
    int32_t result = -1;

    if (distances[index] <= 2 * AiAttack_GetReach(spotted_unit.GetValues())) {
        result = labels[index];
    }

    return result;
}

/* The kind of threat that an enemy unit is, 0 for a turret.
 */
static uint32_t TaskDefenseReserve_GetThreatKind(const SpottedUnit& spotted_unit) {
    const uint32_t unit_flags = spotted_unit.GetUnitFlags();
    uint32_t result = 0;

    if (unit_flags & MOBILE_AIR_UNIT) {
        result = DEFENSE_THREAT_AIR;

    } else if (spotted_unit.GetUnitType() == COMMANDO) {
        result = DEFENSE_THREAT_LAND_STEALTH;

    } else if (spotted_unit.GetUnitType() == SUBMARNE) {
        result = DEFENSE_THREAT_SEA_STEALTH;

    } else if (unit_flags & MOBILE_SEA_UNIT) {
        result = DEFENSE_THREAT_SEA;

    } else if (unit_flags & MOBILE_LAND_UNIT) {
        result = DEFENSE_THREAT_LAND;
    }

    return result;
}

bool TaskDefenseReserve::IsAdjacentToWater(UnitInfo* unit) {
    Point position;
    Rect bounds;
    int32_t unit_size;

    rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    if (unit->flags & BUILDING) {
        unit_size = 2;

    } else {
        unit_size = 1;
    }

    position.x = unit->grid_x - 1;
    position.y = unit->grid_y + unit_size;

    for (int32_t direction = 0; direction < 8; direction += 2) {
        for (int32_t range = 0; range < unit_size + 1; ++range) {
            position += DIRECTION_OFFSETS[direction];

            if (Access_IsInsideBounds(&bounds, &position) &&
                Access_GetModifiedSurfaceType(position.x, position.y) == SURFACE_TYPE_WATER) {
                return true;
            }
        }
    }

    return false;
}

void TaskDefenseReserve::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    if (result != TASKMOVE_RESULT_SUCCESS || !AiAttack_EvaluateAssault(unit, task, &MoveFinishedCallback)) {
        if (unit->IsReadyForOrders(task)) {
            dynamic_cast<TaskDefenseReserve*>(task)->SendHome(unit);
        }
    }
}

/* A member does not follow attacks away from its area. It stays there unless it has a target in reach.
 */
void TaskDefenseReserve::SendHome(UnitInfo* unit) {
    SmartPointer<Task> move_home_task(new (std::nothrow) TaskMoveHome(unit, this));

    TaskManager.AppendTask(*move_home_task);
}

/* The turrets of an area take on the threats that they can fight, and the managers need what is left of their kinds.
 * The two for land and the two for sea halve it, the two against aircraft split it by the value of the area's
 * buildings inland and on the shore. Turrets do not see Infiltrators and Submarines.
 */
void TaskDefenseReserve::PlanNeeds(DefenseArea& area) {
    const int32_t assets = area.assets_land + area.assets_sea;

    area.threats.TakeOn(area.turrets, DEFENSE_THREAT_LAND | DEFENSE_THREAT_SEA | DEFENSE_THREAT_AIR, GoalPercent);

    for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
        area.needs[i] = area.threats.GetLeft(TaskDefenseReserve_Threats[i]) > 0 ? CombatForce::FullShare : 0;
    }

    area.needs[DEFENSE_TYPE_BASIC_LAND] /= 2;
    area.needs[DEFENSE_TYPE_ADVANCED_LAND] /= 2;
    area.needs[DEFENSE_TYPE_BASIC_SEA] /= 2;
    area.needs[DEFENSE_TYPE_ADVANCED_SEA] /= 2;

    if (assets > 0) {
        area.needs[DEFENSE_TYPE_LAND_ANTIAIR] = static_cast<int32_t>(
            static_cast<int64_t>(area.needs[DEFENSE_TYPE_LAND_ANTIAIR]) * area.assets_land / assets);
    }

    area.needs[DEFENSE_TYPE_SEA_ANTIAIR] -= area.needs[DEFENSE_TYPE_LAND_ANTIAIR];
}

/* The share that the unit takes on of the threats which the manager fights in the area.
 */
int32_t TaskDefenseReserve::GetShare(const DefenseArea& area, int32_t manager, UnitInfo& unit) {
    return area.threats.GetShare(unit.GetUnitType(), unit.GetBaseValues(), TaskDefenseReserve_Threats[manager],
                                 GoalPercent);
}

/* Only an idle member leaves, a member that waits in a repair shop too: one in repair, reload, upgrade or an attack
 * stays until that is over.
 */
bool TaskDefenseReserve::IsReleasable(UnitInfo& unit) {
    Task* const task = unit.GetTask();

    return (Task_IsReadyToTakeOrders(&unit) || IsStationed(unit)) &&
           (task == this || (task && task->GetParent() == this && task->GetType() == TaskType_TaskMoveHome));
}

/* Whether the unit waits stored in a repair shop.
 */
bool TaskDefenseReserve::IsStationed(UnitInfo& unit) {
    return unit.GetOrder() == ORDER_IDLE && unit.GetOrderState() == ORDER_STATE_STORE && unit.GetParent() &&
           (unit.GetParent()->flags & STATIONARY);
}

/* An enemy of the type at the site alarms a member that waits in the shop when the member can fire at it and the site
 * lies within the member's range plus speed of the shop.
 */
bool TaskDefenseReserve::IsAlarm(UnitInfo& unit, UnitInfo& shop, Point site, ResourceID target_type) {
    const int32_t reach =
        unit.GetBaseValues()->GetAttribute(ATTRIB_RANGE) + unit.GetBaseValues()->GetAttribute(ATTRIB_SPEED);

    return Access_IsValidAttackTargetType(unit.GetUnitType(), target_type) &&
           Access_GetSquaredDistance(&shop, site) <= reach * reach;
}

/* Whether an enemy in sight alarms the member at the shop.
 */
bool TaskDefenseReserve::IsStationAlarmed(UnitInfo& unit, UnitInfo& shop) {
    for (auto it = AiPlayer_Teams[m_team].GetSpottedUnits().Begin(),
              it_end = AiPlayer_Teams[m_team].GetSpottedUnits().End();
         it != it_end; ++it) {
        if (AiPlayer_Teams[m_team].IsEnemyTeam((*it).GetUnitTeam()) && (*it).IsVisible() &&
            IsAlarm(unit, shop, (*it).GetLastPosition(), (*it).GetUnitType())) {
            return true;
        }
    }

    return false;
}

/* Whether a member of the area can wait stored in the shop: the shop stands in the area and takes the member, it keeps
 * StationFreeSlots slots free, and no enemy in sight alarms the member there. Damaged members wait outside, and so do
 * those that can fire at aircraft, which strike and leave within a turn, and those that detect hidden units, as a
 * stored unit detects nothing.
 */
bool TaskDefenseReserve::IsStation(UnitInfo& unit, UnitInfo& shop, int32_t area) {
    return shop.team == m_team && shop.hits > 0 && (shop.flags & STATIONARY) &&
           unit.hits == unit.GetBaseValues()->GetAttribute(ATTRIB_HITS) &&
           !(Access_GetValidAttackTargetTypes(unit.GetUnitType()) & MOBILE_AIR_UNIT) &&
           !Access_IsStealthLandDetector(unit.GetUnitType()) && !Access_IsStealthSeaDetector(unit.GetUnitType()) &&
           IsInsideArea(area, Point(shop.grid_x, shop.grid_y)) &&
           Access_GetReceiverUnit(&unit, shop.grid_x, shop.grid_y) == &shop &&
           Access_GetStoredUnitCount(&shop) + StationFreeSlots < shop.GetBaseValues()->GetAttribute(ATTRIB_STORAGE) &&
           !IsStationAlarmed(unit, shop);
}

/* Takes a unit out of the repair shop it waits in.
 */
void TaskDefenseReserve::LeaveStation(UnitInfo& unit) {
    SmartPointer<Task> task(new (std::nothrow) TaskActivate(&unit, this, unit.GetParent()));

    AILOG(log, "Station: {} {} leaves {} at [{},{}].", ResourceManager_GetUnit(unit.GetUnitType()).GetId(),
          unit.unit_id, ResourceManager_GetUnit(unit.GetParent()->GetUnitType()).GetId(), unit.GetParent()->grid_x + 1,
          unit.GetParent()->grid_y + 1);

    TaskManager.AppendTask(*task);
}

/* The nearest area that needs more of what the manager holds and where the unit helps, or -1.
 */
int32_t TaskDefenseReserve::FindHome(int32_t manager, UnitInfo& unit) {
    int32_t result = -1;
    int32_t minimum_distance = INT32_MAX;

    for (uint32_t i = 0; i < areas.size(); ++i) {
        if (areas[i].held[manager] < areas[i].needs[manager]) {
            const int32_t distance = Access_GetSquaredDistance(&unit, areas[i].center);

            if (distance < minimum_distance && GetShare(areas[i], manager, unit) > 0) {
                minimum_distance = distance;
                result = static_cast<int32_t>(i);
            }
        }
    }

    return result;
}

void TaskDefenseReserve::JoinArea(int32_t index, int32_t manager, UnitInfo& unit) {
    DefenseArea& defense_area = areas[index];
    DefenseHome& home = homes[unit.GetId()];

    home.site = defense_area.site;
    home.area_index = index;
    home.manager = manager;
    home.share = GetShare(defense_area, manager, unit);

    defense_area.held[manager] += home.share;
}

/* The area that a mobile member defends, or -1.
 */
int32_t TaskDefenseReserve::GetHomeArea(UnitInfo& unit) {
    const auto home = homes.find(unit.GetId());
    int32_t result = -1;

    if (home != homes.end() && home->second.area_index >= 0 &&
        home->second.area_index < static_cast<int32_t>(areas.size())) {
        result = home->second.area_index;
    }

    return result;
}

/* Whether a cell lies within PostDistance cells of the area's buildings and nearer to them than to another area.
 */
bool TaskDefenseReserve::IsInsideArea(int32_t area, Point cell) const {
    const int32_t index = cell.x * ResourceManager_MapSize.y + cell.y;

    return labels[index] == area && distances[index] <= 2 * PostDistance;
}

/* Whether a cell lies within RingDistance cells of the area's buildings, where the turrets cover them.
 */
bool TaskDefenseReserve::IsTurretRing(int32_t area, Point cell) const {
    const int32_t index = cell.x * ResourceManager_MapSize.y + cell.y;

    return labels[index] == area && distances[index] <= 2 * RingDistance;
}

/* A post is a cell of the area outside its buildings from which the team's stationary units see farther than the
 * longest range of the armed enemy records in every direction. Posts nearer the area's threats score higher; 0 is no
 * post.
 */
uint8_t TaskDefenseReserve::GetPostScore(int32_t area, Point cell) const {
    const int32_t index = cell.x * ResourceManager_MapSize.y + cell.y;
    uint8_t result = 0;

    if (labels[index] == area && distances[index] > 0 && distances[index] <= 2 * PostDistance &&
        sight_margins[index] > 2 * enemy_range) {
        int32_t nearest = 126;

        for (const Point& threat_site : areas[area].threat_sites) {
            nearest = std::min(nearest, Access_GetApproximateDistance(cell.x - threat_site.x, cell.y - threat_site.y));
        }

        result = static_cast<uint8_t>(127 - nearest);
    }

    return result;
}

/* Groups the team's 2x2 buildings and radars, connected or not: two of them share an area when their footprints lie
 * within the team's base gun turret range of each other. The labels give the nearest area of each cell.
 */
void TaskDefenseReserve::BuildAreas() {
    const int32_t height = ResourceManager_MapSize.y;
    const int32_t cells = ResourceManager_MapSize.x * height;
    const int32_t link =
        UnitsManager_TeamInfo[m_team].team_units->GetBaseUnitValues(GUNTURRT)->GetAttribute(ATTRIB_RANGE);
    std::vector<UnitInfo*> buildings;
    std::vector<Rect> footprints;
    std::vector<int32_t> roots;
    std::vector<int32_t> indices;
    std::vector<int32_t> sums_x;
    std::vector<int32_t> sums_y;

    areas.clear();
    labels.assign(cells, -1);
    distances.assign(cells, INT32_MAX / 2);

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team && (*it).hits > 0 && (((*it).flags & BUILDING) || (*it).GetUnitType() == RADAR)) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            roots.push_back(static_cast<int32_t>(buildings.size()));
            buildings.push_back(it->Get());
            footprints.push_back(bounds);
        }
    }

    for (uint32_t i = 0; i < buildings.size(); ++i) {
        for (uint32_t j = i + 1; j < buildings.size(); ++j) {
            if (TaskDefenseReserve_IsWithin(footprints[i], footprints[j], link)) {
                roots[TaskDefenseReserve_FindRoot(roots, i)] = TaskDefenseReserve_FindRoot(roots, j);
            }
        }
    }

    indices.assign(buildings.size(), -1);

    for (uint32_t i = 0; i < buildings.size(); ++i) {
        UnitInfo* const building = buildings[i];
        const int32_t root = TaskDefenseReserve_FindRoot(roots, i);
        const int32_t value = building->GetNormalRateBuildCost();

        if (indices[root] < 0) {
            DefenseArea defense_area{};

            indices[root] = static_cast<int32_t>(areas.size());

            areas.push_back(defense_area);
            sums_x.push_back(0);
            sums_y.push_back(0);
        }

        const int32_t index = indices[root];
        DefenseArea& defense_area = areas[index];

        if (defense_area.buildings == 0 || value > defense_area.site_value) {
            defense_area.site = Point(building->grid_x, building->grid_y);
            defense_area.site_value = value;
        }

        sums_x[index] += building->grid_x;
        sums_y[index] += building->grid_y;
        ++defense_area.buildings;

        if (IsAdjacentToWater(building)) {
            defense_area.assets_sea += value;

        } else {
            defense_area.assets_land += value;
        }

        for (int32_t x = footprints[i].ulx; x < footprints[i].lrx; ++x) {
            for (int32_t y = footprints[i].uly; y < footprints[i].lry; ++y) {
                distances[x * height + y] = 0;
                labels[x * height + y] = index;
            }
        }
    }

    for (uint32_t i = 0; i < areas.size(); ++i) {
        areas[i].center = Point(sums_x[i] / areas[i].buildings, sums_y[i] / areas[i].buildings);
    }

    TaskDefenseReserve_PropagateDistances(distances, &labels);

    AILOG(log, "Defense areas: {} areas of {} buildings, link {} cells.", areas.size(), buildings.size(), link);
}

/* The distance from every cell to the nearest cell that the team's stationary units do not see.
 */
void TaskDefenseReserve::BuildSight() {
    const int32_t width = ResourceManager_MapSize.x;
    const int32_t height = ResourceManager_MapSize.y;
    std::vector<uint8_t> seen(width * height, 0);

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team && (*it).hits > 0) {
            const int32_t scan = (*it).GetBaseValues()->GetAttribute(ATTRIB_SCAN);

            if (scan > 0) {
                Rect bounds;

                (*it).GetBounds(&bounds);

                for (int32_t x = std::max(0, bounds.ulx - scan); x < std::min(width, bounds.lrx + scan); ++x) {
                    const int32_t dx = TaskDefenseReserve_GetGap(x, bounds.ulx, bounds.lrx);

                    for (int32_t y = std::max(0, bounds.uly - scan); y < std::min(height, bounds.lry + scan); ++y) {
                        const int32_t dy = TaskDefenseReserve_GetGap(y, bounds.uly, bounds.lry);

                        if (dx * dx + dy * dy <= scan * scan) {
                            seen[x * height + y] = 1;
                        }
                    }
                }
            }
        }
    }

    sight_margins.assign(width * height, 0);

    for (int32_t i = 0; i < width * height; ++i) {
        if (seen[i]) {
            sight_margins[i] = INT32_MAX / 2;
        }
    }

    TaskDefenseReserve_PropagateDistances(sight_margins, nullptr);
}

/* The areas and the team's sight change only with the team's stationary units, so they are built again only then.
 */
void TaskDefenseReserve::UpdateAreas() {
    const int32_t cells = ResourceManager_MapSize.x * ResourceManager_MapSize.y;
    std::vector<uint32_t> ids;
    std::vector<int32_t> scans;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team && (*it).hits > 0) {
            ids.push_back((*it).GetId());
            scans.push_back((*it).GetBaseValues()->GetAttribute(ATTRIB_SCAN));
        }
    }

    if (static_cast<int32_t>(labels.size()) != cells || ids != stationary_ids || scans != stationary_scans) {
        stationary_ids.swap(ids);
        stationary_scans.swap(scans);

        BuildAreas();
        BuildSight();
    }
}

/* Assigns each armed enemy record within its reach of an area's buildings to the nearest area and each own turret to
 * the nearest area within its range, connected or not, and plans what each area needs.
 */
void TaskDefenseReserve::UpdateThreats() {
    const int32_t height = ResourceManager_MapSize.y;

    for (auto& defense_area : areas) {
        defense_area.threats.Clear();
        defense_area.turrets.Clear();
        defense_area.threat_sites.clear();

        for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
            defense_area.needs[i] = 0;
            defense_area.held[i] = 0;
        }
    }

    for (auto& home : homes) {
        home.second.area_index = -1;
    }

    enemy_range = 0;

    /* threats come from the armed enemy units that the team has spotted, never from the enemies' unit lists */
    for (auto it = AiPlayer_Teams[m_team].GetSpottedUnits().Begin(),
              it_end = AiPlayer_Teams[m_team].GetSpottedUnits().End();
         it != it_end; ++it) {
        UnitValues* const values = (*it).GetValues();

        if (AiPlayer_Teams[m_team].IsEnemyTeam((*it).GetUnitTeam()) && values->GetAttribute(ATTRIB_ATTACK) > 0) {
            const int32_t index = TaskDefenseReserve_GetThreatenedArea(*it, distances, labels);

            enemy_range = std::max(enemy_range, values->GetAttribute(ATTRIB_RANGE));

            if (index >= 0) {
                const uint32_t kind = TaskDefenseReserve_GetThreatKind(*it);

                areas[index].threat_sites.push_back((*it).GetLastPosition());

                if (kind) {
                    areas[index].threats.Add((*it).GetUnitType(), values, kind);
                }
            }
        }
    }

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team && (*it).hits > 0 && (*it).GetBaseValues()->GetAttribute(ATTRIB_ATTACK) > 0) {
            const int32_t index = (*it).grid_x * height + (*it).grid_y;

            if (labels[index] >= 0 && distances[index] <= 2 * (*it).GetBaseValues()->GetAttribute(ATTRIB_RANGE)) {
                areas[labels[index]].turrets.Add((*it).GetUnitType(), (*it).GetBaseValues(), CombatForce::AllKinds);
            }
        }
    }

    for (auto& defense_area : areas) {
        PlanNeeds(defense_area);
    }
}

/* Gives each mobile member the area it defends. The members of an area beyond its need go back to the task manager,
 * the farthest first, and so do members that no area needs. A new home changes the counts only; it moves no unit.
 */
void TaskDefenseReserve::UpdateMembers() {
    AILOG(log, "Defense reserve: members, longest enemy range {}.", enemy_range);

    const int32_t height = ResourceManager_MapSize.y;
    std::vector<DefenseReserveRank> ranks;
    std::vector<DefenseReserveRank> homeless;
    std::vector<SmartPointer<UnitInfo>> releases;

    for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
        for (auto it = managers[i].GetUnits().Begin(), it_end = managers[i].GetUnits().End(); it != it_end; ++it) {
            if (!((*it).flags & STATIONARY)) {
                const auto home = homes.find((*it).GetId());
                DefenseReserveRank rank;

                rank.manager = i;
                rank.area_index = -1;
                rank.distance = 0;
                rank.id = (*it).GetId();
                rank.unit = it->Get();

                if (home != homes.end()) {
                    rank.area_index = labels[home->second.site.x * height + home->second.site.y];
                }

                if (rank.area_index >= 0) {
                    rank.distance = Access_GetSquaredDistance(it->Get(), areas[rank.area_index].center);

                    ranks.push_back(rank);

                } else {
                    homeless.push_back(rank);
                }
            }
        }
    }

    std::sort(ranks.begin(), ranks.end());

    for (const auto& rank : ranks) {
        const DefenseArea& defense_area = areas[rank.area_index];

        if ((defense_area.held[rank.manager] < defense_area.needs[rank.manager] &&
             GetShare(defense_area, rank.manager, *rank.unit) > 0) ||
            !IsReleasable(*rank.unit)) {
            JoinArea(rank.area_index, rank.manager, *rank.unit);

        } else {
            AILOG_LOG(log, "Release {} {} at [{},{}] from the area at [{},{}].",
                      ResourceManager_GetUnit(rank.unit->GetUnitType()).GetId(), rank.unit->unit_id,
                      rank.unit->grid_x + 1, rank.unit->grid_y + 1, defense_area.site.x + 1, defense_area.site.y + 1);

            releases.push_back(rank.unit);
        }
    }

    for (const auto& member : homeless) {
        UnitInfo* const unit = member.unit;
        const int32_t index = FindHome(member.manager, *unit);

        if (index >= 0) {
            JoinArea(index, member.manager, *unit);

        } else if (IsReleasable(*unit)) {
            AILOG_LOG(log, "Release {} {} at [{},{}], no area needs it.",
                      ResourceManager_GetUnit(unit->GetUnitType()).GetId(), unit->unit_id, unit->grid_x + 1,
                      unit->grid_y + 1);

            releases.push_back(unit);
        }
    }

#if !defined(NDEBUG)
    for (const auto& defense_area : areas) {
        if (defense_area.threats.GetCount(CombatForce::AllKinds) > 0) {
            AILOG_LOG(log, "Area at [{},{}]: {}threats {}, turrets {}.", defense_area.site.x + 1,
                      defense_area.site.y + 1, GetCensus(defense_area), defense_area.threats.GetCensus(),
                      defense_area.turrets.GetCensus());
        }
    }
#endif /* !defined(NDEBUG) */

    for (auto& unit : releases) {
        if (IsStationed(*unit)) {
            unit->RemoveTasks();

            LeaveStation(*unit);

        } else {
            TaskManager.ClearUnitTasksAndRemindAvailable(&*unit);
        }
    }
}

/* What each area lacks from the manager.
 */
std::vector<DefenseDemand> TaskDefenseReserve::GetDemands(int32_t manager) const {
    std::vector<DefenseDemand> result;

    for (const auto& defense_area : areas) {
        DefenseDemand demand;

        demand.threats = &defense_area.threats;
        demand.kinds = TaskDefenseReserve_Threats[manager];
        demand.lack = defense_area.needs[manager] - defense_area.held[manager];

        result.push_back(demand);
    }

    return result;
}

/* The types that an order of the request may become, from the table of the manager that made the request.
 */
WeightTable TaskDefenseReserve::GetOrderTable(ResourceID unit_type, const Task* request) {
    WeightTable result;

    for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
        if (managers[i].HasRequest(request)) {
            std::vector<DefenseDemand> demands = GetDemands(i);

            result = managers[i].GetOrderTable(unit_type, demands, GoalPercent, m_team);
        }
    }

    return result;
}

/* The defender that the factory builds in place of the ordered one, none when no area needs the order any more or the
 * factory builds no equal or better one.
 */
ResourceID TaskDefenseReserve::ChooseUnitType(ResourceID unit_type, ResourceID builder_type, const Task* child) {
    WeightTable table(GetOrderTable(unit_type, child));

    for (uint32_t i = 0; i < table.GetCount(); ++i) {
        if (AiPlayer_Teams[m_team].GetBuilderType(table[i].unit_type) != builder_type) {
            table[i].weight = 0;
        }
    }

    return table.RollUnitType();
}

std::vector<ResourceID> TaskDefenseReserve::FindFactoryTypes(ResourceID unit_type, ResourceID builder_type,
                                                             const Task* child) {
    return AiPlayer_Teams[m_team].GetFactoryTypes(GetOrderTable(unit_type, child), builder_type);
}

#if !defined(NDEBUG)
/* The threats of each kind, how many of them the turrets leave, and what the managers need and hold.
 */
std::string TaskDefenseReserve::GetCensus(const DefenseArea& area) {
    static const char* const names[] = {"land", "sea", "air", "infiltrators", "submarines"};
    std::string result;

    for (uint32_t i = 0; i < std::size(names); ++i) {
        const uint32_t kind = 1u << i;

        if (area.threats.GetCount(kind) > 0) {
            int32_t need = 0;
            int32_t held = 0;

            for (int32_t j = 0; j < TASK_DEFENSE_MANAGER_COUNT; ++j) {
                if (TaskDefenseReserve_Threats[j] == kind) {
                    need += area.needs[j];
                    held += area.held[j];
                }
            }

            result += std::format("{} {}, left {:.1f}, need {}%, held {}%; ", names[i],
                                  area.threats.GetCount(kind) / CombatForce::OneUnit,
                                  static_cast<double>(area.threats.GetLeft(kind)) / CombatForce::OneUnit,
                                  need / (CombatForce::FullShare / 100), held / (CombatForce::FullShare / 100));
        }
    }

    return result;
}
#endif /* !defined(NDEBUG) */

TaskDefenseReserve::TaskDefenseReserve(uint16_t team_, Point site_)
    : Task(team_, nullptr, TASK_PRIORITY_DEFENSE_RESERVE) {
    int32_t ai_strategy = AiPlayer_Teams[m_team].GetStrategy();
    site = site_;

    managers[DEFENSE_TYPE_BASIC_LAND].AddRule(m_team, ALNTANK, 1);
    managers[DEFENSE_TYPE_BASIC_LAND].AddRule(m_team, GUNTURRT, 1);

    if (ai_strategy != AI_STRATEGY_AIR && ai_strategy != AI_STRATEGY_FAST_ATTACK &&
        ai_strategy != AI_STRATEGY_SCOUT_HORDE) {
        managers[DEFENSE_TYPE_BASIC_LAND].AddRule(m_team, TANK, 12);
    }

    if (ai_strategy != AI_STRATEGY_TANK_HORDE) {
        managers[DEFENSE_TYPE_BASIC_LAND].AddRule(m_team, BOMBER, 6);
    }

    managers[DEFENSE_TYPE_ADVANCED_LAND].AddRule(m_team, ALNASGUN, 1);
    managers[DEFENSE_TYPE_ADVANCED_LAND].AddRule(m_team, ARTYTRRT, 1);
    managers[DEFENSE_TYPE_ADVANCED_LAND].AddRule(m_team, ANTIMSSL, 1);

    if (ai_strategy != AI_STRATEGY_MISSILES) {
        managers[DEFENSE_TYPE_ADVANCED_LAND].AddRule(m_team, ARTILLRY, 4);
    }

    if (ai_strategy != AI_STRATEGY_FAST_ATTACK && ai_strategy != AI_STRATEGY_SCOUT_HORDE) {
        managers[DEFENSE_TYPE_ADVANCED_LAND].AddRule(m_team, ROCKTLCH, 5);
        managers[DEFENSE_TYPE_ADVANCED_LAND].AddRule(m_team, MISSLLCH, 10);
    }

    managers[DEFENSE_TYPE_LAND_ANTIAIR].AddRule(m_team, ANTIAIR, 1);

    if (ai_strategy != AI_STRATEGY_FAST_ATTACK) {
        managers[DEFENSE_TYPE_LAND_ANTIAIR].AddRule(m_team, FIGHTER, 12);
    }

    if (ai_strategy != AI_STRATEGY_AIR) {
        managers[DEFENSE_TYPE_LAND_ANTIAIR].AddRule(m_team, SP_FLAK, 6);
    }

    managers[DEFENSE_TYPE_LAND_ANTIAIR].AddRule(m_team, ALNPLANE, 1);

    managers[DEFENSE_TYPE_LAND_STEALTH].AddRule(m_team, INFANTRY, 12);

    managers[DEFENSE_TYPE_SEA_STEALTH].AddRule(m_team, CORVETTE, 12);

    if (ai_strategy != AI_STRATEGY_AIR && ai_strategy != AI_STRATEGY_FAST_ATTACK &&
        ai_strategy != AI_STRATEGY_SCOUT_HORDE) {
        managers[DEFENSE_TYPE_BASIC_SEA].AddRule(m_team, BATTLSHP, 6);
    }

    managers[DEFENSE_TYPE_BASIC_SEA].AddRule(m_team, GUNTURRT, 1);
    managers[DEFENSE_TYPE_BASIC_SEA].AddRule(m_team, JUGGRNT, 1);

    if (ai_strategy != AI_STRATEGY_SEA && ai_strategy != AI_STRATEGY_TANK_HORDE) {
        managers[DEFENSE_TYPE_BASIC_SEA].AddRule(m_team, BOMBER, 6);
    }

    managers[DEFENSE_TYPE_ADVANCED_SEA].AddRule(m_team, MSSLBOAT, 20);
    managers[DEFENSE_TYPE_ADVANCED_SEA].AddRule(m_team, ARTYTRRT, 1);
    managers[DEFENSE_TYPE_ADVANCED_SEA].AddRule(m_team, ANTIMSSL, 1);

    managers[DEFENSE_TYPE_SEA_ANTIAIR].AddRule(m_team, ANTIAIR, 1);

    if (ai_strategy != AI_STRATEGY_AIR) {
        managers[DEFENSE_TYPE_SEA_ANTIAIR].AddRule(m_team, FASTBOAT, 6);
    }

    if (ai_strategy != AI_STRATEGY_SEA && ai_strategy != AI_STRATEGY_FAST_ATTACK &&
        ai_strategy != AI_STRATEGY_SCOUT_HORDE) {
        managers[DEFENSE_TYPE_SEA_ANTIAIR].AddRule(m_team, FIGHTER, 12);
    }

    managers[DEFENSE_TYPE_SEA_ANTIAIR].AddRule(m_team, ALNPLANE, 1);
}

TaskDefenseReserve::~TaskDefenseReserve() {}

/* Turrets are always taken for their upkeep, mobile units only while an area needs more of their kind.
 */
bool TaskDefenseReserve::IsUnitUsable(UnitInfo& unit) {
    if (unit.GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) > 0) {
        for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
            if (managers[i].HasRule(unit.GetUnitType()) && ((unit.flags & STATIONARY) || FindHome(i, unit) >= 0)) {
                return true;
            }
        }
    }

    return false;
}

std::string TaskDefenseReserve::WriteStatusLog() const { return "Defense Reserve"; }

uint8_t TaskDefenseReserve::GetType() const { return TaskType_TaskDefenseReserve; }

void TaskDefenseReserve::AddUnit(UnitInfo& unit) {
    for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
        if (managers[i].HasRule(unit.GetUnitType())) {
            const int32_t index = (unit.flags & STATIONARY) ? -1 : FindHome(i, unit);

            if ((unit.flags & STATIONARY) || index >= 0) {
                managers[i].AddUnit(&unit);

                if (index >= 0) {
                    AILOG(log, "Defense reserve: {} {} defends the area at [{},{}].",
                          ResourceManager_GetUnit(unit.GetUnitType()).GetId(), unit.unit_id, areas[index].site.x + 1,
                          areas[index].site.y + 1);

                    JoinArea(index, i, unit);
                }

                unit.AddTask(this);
                unit.ScheduleDelayedTasks(false);

                return;
            }
        }
    }
}

void TaskDefenseReserve::BeginTurn() {
    if (!IsScheduledForTurnEnd()) {
        TaskManager.AppendReminder(new (std::nothrow) class RemindTurnEnd(*this));
    }
}

void TaskDefenseReserve::EndTurn() {
    int32_t unit_counts[UNIT_END];

    UpdateAreas();
    UpdateThreats();
    UpdateMembers();

    memset(unit_counts, 0, sizeof(unit_counts));

    for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
        managers[i].MaintainDefences(this);

        for (auto it = managers[i].GetUnits().Begin(), it_end = managers[i].GetUnits().End(); it != it_end; ++it) {
            if (IsStationed(*it) && (*it).GetTask() == this) {
                Task_RemindMoveFinished(it->Get());
            }
        }
    }

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team) {
            ++unit_counts[(*it).GetUnitType()];
        }
    }

    ++unit_counts[AIRPLT];
    ++unit_counts[LANDPLT];
    ++unit_counts[LIGHTPLT];
    ++unit_counts[SHIPYARD];
    ++unit_counts[TRAINHAL];

    for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
        managers[i].EvaluateNeeds(m_team, unit_counts);
    }

    for (const int32_t manager : TaskDefenseReserve_PlanningOrder) {
        std::vector<DefenseDemand> demands = GetDemands(manager);

        managers[manager].PlanDefenses(demands, GoalPercent, this, site, unit_counts);
    }
}

bool TaskDefenseReserve::Execute(UnitInfo& unit) {
    bool result;

    if (unit.speed > 0 && unit.IsReadyForOrders(this)) {
        if (!AiAttack_EvaluateAssault(&unit, this, &MoveFinishedCallback)) {
            SendHome(&unit);
        }

        result = true;

    } else if (IsStationed(unit) && unit.GetTask() == this && IsStationAlarmed(unit, *unit.GetParent())) {
        LeaveStation(unit);

        result = true;

    } else {
        result = false;
    }

    return result;
}

/* A member that waits in a repair shop and that the spotted enemy alarms is reminded, so that it comes out.
 */
void TaskDefenseReserve::EventEnemyUnitSpotted(UnitInfo& unit) {
    if (AiPlayer_Teams[m_team].IsEnemyTeam(unit.team) && unit.IsVisibleToTeam(m_team)) {
        for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
            for (auto it = managers[i].GetUnits().Begin(), it_end = managers[i].GetUnits().End(); it != it_end; ++it) {
                if (IsStationed(*it) && (*it).GetTask() == this &&
                    IsAlarm(*it, *(*it).GetParent(), Point(unit.grid_x, unit.grid_y), unit.GetUnitType())) {
                    Task_RemindMoveFinished(it->Get());
                }
            }
        }
    }
}

void TaskDefenseReserve::RemoveSelf() {
    for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
        managers[i].ClearUnitsList();
    }

    homes.clear();
    areas.clear();

    m_parent = nullptr;

    TaskManager.RemoveTask(*this);
}

void TaskDefenseReserve::RemoveUnit(UnitInfo& unit) {
    const auto home = homes.find(unit.GetId());

    if (home != homes.end()) {
        if (home->second.area_index >= 0 && home->second.area_index < static_cast<int32_t>(areas.size())) {
            areas[home->second.area_index].held[home->second.manager] -= home->second.share;
        }

        homes.erase(home);
    }

    for (int32_t i = 0; i < TASK_DEFENSE_MANAGER_COUNT; ++i) {
        managers[i].RemoveUnit(&unit);
    }
}
