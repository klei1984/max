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

#include "taskmovehome.hpp"

#include <cstdlib>
#include <vector>

#include "access.hpp"
#include "accessmap.hpp"
#include "ai.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "base_circles.hpp"
#include "game_manager.hpp"
#include "pathfill.hpp"
#include "task_manager.hpp"
#include "taskactivate.hpp"
#include "taskattackreserve.hpp"
#include "taskdefensereserve.hpp"
#include "taskmove.hpp"
#include "units_manager.hpp"
#include "zonewalker.hpp"

TaskMoveHome::TaskMoveHome(UnitInfo* unit_, Task* task) : Task(unit_->team, task, task->GetPriority()) { unit = unit_; }

TaskMoveHome::~TaskMoveHome() {}

void TaskMoveHome::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    unit->RemoveTask(task, false);
    TaskManager.RemoveTask(*task);
}

/* The defense reserve whose member the unit is, or null for every other owner.
 */
TaskDefenseReserve* TaskMoveHome::GetDefenseReserve() {
    Task* const parent = GetParent();
    TaskDefenseReserve* result = nullptr;

    if (parent && parent->GetType() == TaskType_TaskDefenseReserve) {
        result = dynamic_cast<TaskDefenseReserve*>(parent);
    }

    return result;
}

/* The attack reserve whose member the unit is, or null for every other owner.
 */
TaskAttackReserve* TaskMoveHome::GetAttackReserve() {
    Task* const parent = GetParent();
    TaskAttackReserve* result = nullptr;

    if (parent && parent->GetType() == TaskType_TaskAttackReserve) {
        result = dynamic_cast<TaskAttackReserve*>(parent);
    }

    return result;
}

void TaskMoveHome::PopulateTeamZones(AccessMap& map) {
    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team) {
            Point site;
            Rect bounds;

            (*it).GetBounds(&bounds);

            bounds.ulx = std::max(0, bounds.ulx - 2);
            bounds.lrx = std::min(static_cast<int32_t>(ResourceManager_MapSize.x), bounds.lrx + 2);
            bounds.uly = std::max(0, bounds.uly - 2);
            bounds.lry = std::min(static_cast<int32_t>(ResourceManager_MapSize.y), bounds.lry + 2);

            for (site.x = bounds.ulx; site.x < bounds.lrx; ++site.x) {
                for (site.y = bounds.uly; site.y < bounds.lry; ++site.y) {
                    map(site.x, site.y) = 1;
                }
            }
        }
    }
}

/* The cells next to the buildings of the member's defense area, where its turrets cover them.
 */
void TaskMoveHome::PopulateAreaZones(AccessMap& map, TaskDefenseReserve& reserve, int32_t area) {
    Point site;

    for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
        for (site.y = 0; site.y < ResourceManager_MapSize.y; ++site.y) {
            if (reserve.IsTurretRing(area, site)) {
                map(site.x, site.y) = 1;
            }
        }
    }
}

void TaskMoveHome::PopulateDefenses(AccessMap& map, ResourceID unit_type) {
    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team && (*it).GetUnitType() == unit_type && (*it).GetOrder() != ORDER_IDLE &&
            (*it).ammo > (*it).GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) &&
            (*it).hits == (*it).GetBaseValues()->GetAttribute(ATTRIB_HITS)) {
            int32_t unit_range = (*it).GetBaseValues()->GetAttribute(ATTRIB_RANGE);

            if (unit_range > 0) {
                ZoneWalker walker(Point((*it).grid_x, (*it).grid_y), unit_range);
                int32_t damage_potential = (*it).GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) *
                                           (*it).GetBaseValues()->GetAttribute(ATTRIB_ATTACK);

                do {
                    uint8_t& map_site = map(walker.GetGridX(), walker.GetGridY());

                    if (map_site) {
                        if (map_site + damage_potential < 127) {
                            map_site += damage_potential;

                        } else {
                            map_site = 127;
                        }
                    }

                } while (walker.FindNext());
            }
        }
    }
}

void TaskMoveHome::PopulateOccupiedSites(AccessMap& map, SmartList<UnitInfo>* units) {
    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        if ((*it).GetOrder() != ORDER_IDLE && (it->Get()) != &*unit) {
            Point site;
            Rect bounds;

            (*it).GetBounds(&bounds);

            for (site.x = bounds.ulx; site.x < bounds.lrx; ++site.x) {
                for (site.y = bounds.uly; site.y < bounds.lry; ++site.y) {
                    map(site.x, site.y) = 0;
                }
            }
        }
    }
}

/* Takes out the cells that other units of the unit's domain hold.
 */
void TaskMoveHome::ClearOccupiedSites(AccessMap& map) {
    if (unit->flags & MOBILE_AIR_UNIT) {
        PopulateOccupiedSites(map, &UnitsManager_MobileAirUnits);

    } else {
        PopulateOccupiedSites(map, &UnitsManager_MobileLandSeaUnits);
        PopulateOccupiedSites(map, &UnitsManager_StationaryUnits);
    }
}

/* The free, safe and reachable post of the member's area nearest the area's threats, and among equal ones the
 * nearest to the unit.
 */
bool TaskMoveHome::FindPost(AccessMap& reachable, TaskDefenseReserve& reserve, int32_t area, Point& destination) {
    AccessMap posts(ResourceManager_GetActiveWorld());
    auto info_map = AiPlayer_Teams[m_team].GetInfoMap();
    Point site;
    int32_t best_score = 0;
    int32_t minimum_distance = INT32_MAX;
    bool result = false;

    for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
        for (site.y = 0; site.y < ResourceManager_MapSize.y; ++site.y) {
            posts(site.x, site.y) = reserve.GetPostScore(area, site);
        }
    }

    ClearOccupiedSites(posts);

    for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
        for (site.y = 0; site.y < ResourceManager_MapSize.y; ++site.y) {
            const int32_t score = posts(site.x, site.y);

            if (score > 0 && reachable(site.x, site.y) > 0 && !(info_map[site.x][site.y] & INFO_MAP_CLEAR_OUT_ZONE)) {
                const int32_t distance = Access_GetApproximateDistance(unit->grid_x - site.x, unit->grid_y - site.y);

                if (score > best_score || (score == best_score && distance < minimum_distance)) {
                    best_score = score;
                    minimum_distance = distance;
                    destination = site;
                    result = true;
                }
            }
        }
    }

    return result;
}

bool TaskMoveHome::IsInsideOwnBase(Point site) const {
    bool result = false;

    for (const BaseCircle& own_base : AiPlayer_Teams[m_team].GetOwnBases()) {
        const int32_t dx = site.x - own_base.center.x;
        const int32_t dy = site.y - own_base.center.y;

        if (dx * dx + dy * dy <= own_base.radius * own_base.radius) {
            result = true;
            break;
        }
    }

    return result;
}

/* Marks the cells the unit reaches over safe cells of its own domain, with only enemy units blocking. A path over safe
 * cells has a safe stop wherever the unit's move ends, so a move there finds a path. The unit's own cell is no stop.
 */
void TaskMoveHome::FillSafeCells(AccessMap& map) {
    const Point position(unit->grid_x, unit->grid_y);
    PathFill filler(map);

    map.Init(&*unit, AccessModifier_EnemySameClassBlocks, CAUTION_LEVEL_AVOID_ALL_DAMAGE);

    if (!(map(position.x, position.y) & 0x1F)) {
        map(position.x, position.y) = 1;
    }

    filler.Fill(position);
}

/* The free, safe and reachable cell nearest the rally point's ideal point, with the distance sideways from the line
 * toward the enemy base weighted twice: outside every own base circle within RallyWindow cells of the ideal point, or
 * inside the home circle, where the enemy's long range units keep the reserve late in a game. A cell the enemy does not
 * see comes first.
 */
bool TaskMoveHome::FindRallySite(const RallyPoint& rally, AccessMap& free_cells, AccessMap& reachable, bool is_inside,
                                 Point& destination) {
    auto info_map = AiPlayer_Teams[m_team].GetInfoMap();
    const int64_t dx = rally.enemy.x - rally.home.x;
    const int64_t dy = rally.enemy.y - rally.home.y;
    const int64_t ideal_along = static_cast<int64_t>(rally.along) * rally.length;
    const Point center = is_inside ? rally.home : rally.ideal;
    const int32_t radius = is_inside ? rally.home_radius : RallyWindow;
    int64_t minimum_score = INT64_MAX;
    int32_t minimum_distance = INT32_MAX;
    bool is_seen = true;
    Point site;
    bool result = false;

    for (site.x = std::max(0, center.x - radius);
         site.x <= std::min(static_cast<int32_t>(ResourceManager_MapSize.x) - 1, center.x + radius); ++site.x) {
        for (site.y = std::max(0, center.y - radius);
             site.y <= std::min(static_cast<int32_t>(ResourceManager_MapSize.y) - 1, center.y + radius); ++site.y) {
            const int32_t offset_x = site.x - center.x;
            const int32_t offset_y = site.y - center.y;

            if (offset_x * offset_x + offset_y * offset_y <= radius * radius && free_cells(site.x, site.y) > 0 &&
                !(info_map[site.x][site.y] & INFO_MAP_CLEAR_OUT_ZONE) && IsInsideOwnBase(site) == is_inside) {
                const int64_t wx = site.x - rally.home.x;
                const int64_t wy = site.y - rally.home.y;
                const int64_t score = std::llabs(wx * dx + wy * dy - ideal_along) + 2 * std::llabs(wx * dy - wy * dx);
                const int32_t distance = Access_GetApproximateDistance(unit->grid_x - site.x, unit->grid_y - site.y);

                if (reachable(site.x, site.y) & 0x20) {
                    const bool is_site_seen = AiPlayer_Teams[m_team].IsInEnemySight(&*unit, site);

                    if ((is_seen && !is_site_seen) ||
                        (is_site_seen == is_seen &&
                         (score < minimum_score || (score == minimum_score && distance < minimum_distance)))) {
                        minimum_score = score;
                        minimum_distance = distance;
                        is_seen = is_site_seen;
                        destination = site;
                        result = true;
                    }
                }
            }
        }
    }

    return result;
}

/* A member of the attack reserve waits at a rally point toward the enemy bases, or inside its base toward them while
 * the enemy holds the ground outside it. A member within RallyStayDistance cells of its rally cell stays where it is.
 */
int32_t TaskMoveHome::MoveToRally(TaskAttackReserve& reserve) {
    std::vector<int32_t> order;
    int32_t result = RALLY_NONE;

    reserve.GetRallyOrder(*unit, order);

    if (!order.empty()) {
        AccessMap free_cells(ResourceManager_GetActiveWorld());
        AccessMap reachable(ResourceManager_GetActiveWorld());
        auto info_map = AiPlayer_Teams[m_team].GetInfoMap();
        const Point position(unit->grid_x, unit->grid_y);
        const bool is_safe = !Ai_IsDangerousLocation(&*unit, position, CAUTION_LEVEL_AVOID_ALL_DAMAGE);
        Point destination = position;
        int32_t index = -1;
        [[maybe_unused]] bool is_inside = false;

        free_cells.Init(&*unit, AccessModifier_SameClassBlocks, CAUTION_LEVEL_AVOID_ALL_DAMAGE);
        free_cells(position.x, position.y) = is_safe ? 1 : 0;

        for (const Point& claimed_site : TaskMove::GetClaimedSites(&*unit)) {
            free_cells(claimed_site.x, claimed_site.y) = 0;
        }

        FillSafeCells(reachable);

        for (uint32_t i = 0; i < order.size() && index < 0; ++i) {
            if (FindRallySite(reserve.GetRally(order[i]), free_cells, reachable, false, destination)) {
                index = order[i];
            }
        }

        for (uint32_t i = 0; i < order.size() && index < 0; ++i) {
            if (FindRallySite(reserve.GetRally(order[i]), free_cells, reachable, true, destination)) {
                index = order[i];
                is_inside = true;
            }
        }

        if (index >= 0) {
            const RallyPoint& rally = reserve.GetRally(index);

            reserve.JoinRally(*unit, index);

            if (is_safe && !(info_map[position.x][position.y] & INFO_MAP_CLEAR_OUT_ZONE) &&
                Access_GetApproximateDistance(position, destination) / 2 <= RallyStayDistance) {
                result = RALLY_STAY;

            } else {
                AILOG(log, "Rally: {} {} to [{},{}] {} the base, toward the enemy base at [{},{}].",
                      ResourceManager_GetUnit(unit->GetUnitType()).GetId(), unit->unit_id, destination.x + 1,
                      destination.y + 1, is_inside ? "inside" : "outside", rally.enemy.x + 1, rally.enemy.y + 1);

                SmartPointer<Task> move_task = new (std::nothrow)
                    TaskMove(&*unit, this, 0, CAUTION_LEVEL_AVOID_ALL_DAMAGE, destination, &MoveFinishedCallback);

                TaskManager.AppendTask(*move_task);

                result = RALLY_MOVE;
            }

        } else {
            reserve.LeaveRally(*unit);
        }
    }

    return result;
}

/* A member of the defense reserve waits stored in a repair shop of its area that takes it. Next to such a shop it
 * boards, otherwise it goes to the free cell next to one that it reaches over safe cells, the nearest to it.
 */
bool TaskMoveHome::MoveToStation(TaskDefenseReserve& reserve) {
    const int32_t area = reserve.GetHomeArea(*unit);
    std::vector<UnitInfo*> stations;
    UnitInfo* adjacent_station = nullptr;
    bool result = false;

    if (area >= 0) {
        for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
             ++it) {
            if ((*it).team == m_team && reserve.IsStation(*unit, *it, area)) {
                stations.push_back(it->Get());

                if (Task_IsAdjacent(it->Get(), unit->grid_x, unit->grid_y)) {
                    adjacent_station = it->Get();
                }
            }
        }
    }

    if (adjacent_station) {
        if (GameManager_IsActiveTurn(m_team)) {
            SmartPointer<Task> task(this);

            AILOG(log, "Station: {} {} boards {} at [{},{}].", ResourceManager_GetUnit(unit->GetUnitType()).GetId(),
                  unit->unit_id, ResourceManager_GetUnit(adjacent_station->GetUnitType()).GetId(),
                  adjacent_station->grid_x + 1, adjacent_station->grid_y + 1);

            Task_EnterShop(&*unit, adjacent_station);

            unit->RemoveTask(this, false);
            unit = nullptr;
            TaskManager.RemoveTask(*this);
        }

        result = true;

    } else if (!stations.empty()) {
        AccessMap free_cells(ResourceManager_GetActiveWorld());
        AccessMap reachable(ResourceManager_GetActiveWorld());
        auto info_map = AiPlayer_Teams[m_team].GetInfoMap();
        UnitInfo* station = nullptr;
        Point destination;
        int32_t minimum_distance = INT32_MAX;

        free_cells.Init(&*unit, AccessModifier_SameClassBlocks, CAUTION_LEVEL_AVOID_ALL_DAMAGE);

        for (const Point& claimed_site : TaskMove::GetClaimedSites(&*unit)) {
            free_cells(claimed_site.x, claimed_site.y) = 0;
        }

        FillSafeCells(reachable);

        for (UnitInfo* shop : stations) {
            for (const Point& cell : TaskActivate_GetExitCells(shop)) {
                if (cell.x >= 0 && cell.x < ResourceManager_MapSize.x && cell.y >= 0 &&
                    cell.y < ResourceManager_MapSize.y && free_cells(cell.x, cell.y) > 0 &&
                    (reachable(cell.x, cell.y) & 0x20) && !(info_map[cell.x][cell.y] & INFO_MAP_CLEAR_OUT_ZONE)) {
                    const int32_t distance =
                        Access_GetApproximateDistance(unit->grid_x - cell.x, unit->grid_y - cell.y);

                    if (distance < minimum_distance) {
                        minimum_distance = distance;
                        destination = cell;
                        station = shop;
                    }
                }
            }
        }

        if (station) {
            AILOG(log, "Station: {} {} to [{},{}] next to {} at [{},{}].",
                  ResourceManager_GetUnit(unit->GetUnitType()).GetId(), unit->unit_id, destination.x + 1,
                  destination.y + 1, ResourceManager_GetUnit(station->GetUnitType()).GetId(), station->grid_x + 1,
                  station->grid_y + 1);

            SmartPointer<Task> move_task = new (std::nothrow)
                TaskMove(&*unit, this, 0, CAUTION_LEVEL_AVOID_ALL_DAMAGE, destination, &MoveFinishedCallback);

            TaskManager.AppendTask(*move_task);

            result = true;
        }
    }

    return result;
}

std::string TaskMoveHome::WriteStatusLog() const { return "Move back to complex"; }

uint8_t TaskMoveHome::GetType() const { return TaskType_TaskMoveHome; }

void TaskMoveHome::Init() {
    unit->AddTask(this);
    Task_RemindMoveFinished(&*unit);
}

void TaskMoveHome::EndTurn() {
    if (unit && unit->IsReadyForOrders(this)) {
        unit->RemoveTask(this);
        unit = nullptr;
        TaskManager.RemoveTask(*this);
    }
}

/* A member of the defense reserve stays anywhere inside its defense area, and otherwise goes to a post of the area
 * or, if there is none, next to the area's buildings under their turret cover. Any other unit stays anywhere next to
 * the team's buildings, and otherwise goes to the cell there with the most turret cover.
 */
bool TaskMoveHome::MoveToBase() {
    TaskDefenseReserve* const reserve = GetDefenseReserve();
    const int32_t area = reserve ? reserve->GetHomeArea(*unit) : -1;
    const World* world = ResourceManager_GetActiveWorld();
    AccessMap map1(world);
    AccessMap map2(world);
    Point destination(unit->grid_x, unit->grid_y);
    Point site;
    auto info_map = AiPlayer_Teams[m_team].GetInfoMap();
    int32_t safety;
    int32_t maximum_safety;
    int32_t distance;
    int32_t minimum_distance = 0;
    bool is_home;
    bool is_post = false;
    bool result;

    if (area >= 0) {
        PopulateAreaZones(map1.GetMap(), *reserve, area);

    } else {
        PopulateTeamZones(map1.GetMap());
    }

    if (unit->flags & MOBILE_AIR_UNIT) {
        PopulateDefenses(map1.GetMap(), ANTIAIR);

    } else {
        PopulateDefenses(map1.GetMap(), GUNTURRT);
        PopulateDefenses(map1.GetMap(), ARTYTRRT);
        PopulateDefenses(map1.GetMap(), ANTIMSSL);
    }

    ClearOccupiedSites(map1.GetMap());

    maximum_safety = map1(unit->grid_x, unit->grid_y);
    is_home = (area >= 0) ? reserve->IsInsideArea(area, destination) : maximum_safety > 0;

    /* a unit at home stays put unless its cell is dangerous or wanted for construction, as moving costs a unit that
     * cannot move and fire its shots
     */
    if (is_home && !(info_map[destination.x][destination.y] & INFO_MAP_CLEAR_OUT_ZONE) &&
        !Ai_IsDangerousLocation(&*unit, destination, CAUTION_LEVEL_AVOID_ALL_DAMAGE)) {
        result = false;

    } else {
        map2.GetMap().Init(&*unit, 2, CAUTION_LEVEL_AVOID_ALL_DAMAGE);

        for (const Point& claimed_site : TaskMove::GetClaimedSites(&*unit)) {
            map2(claimed_site.x, claimed_site.y) = 0;
        }

        if (area >= 0) {
            is_post = FindPost(map2.GetMap(), *reserve, area, destination);
        }

        if (!is_post) {
            for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
                for (site.y = 0; site.y < ResourceManager_MapSize.y; ++site.y) {
                    safety = map1(site.x, site.y);

                    if (safety >= maximum_safety && map2(site.x, site.y) > 0) {
                        if (!(info_map[site.x][site.y] & INFO_MAP_CLEAR_OUT_ZONE)) {
                            distance = Access_GetApproximateDistance(unit->grid_x - site.x, unit->grid_y - site.y);

                            if (safety > maximum_safety || distance < minimum_distance) {
                                minimum_distance = distance;
                                destination = site;
                                maximum_safety = safety;
                            }
                        }
                    }
                }
            }
        }

        if (unit->grid_x != destination.x || unit->grid_y != destination.y) {
            if (area >= 0) {
                AILOG(log, "Move home: {} {} to {} at [{},{}].", ResourceManager_GetUnit(unit->GetUnitType()).GetId(),
                      unit->unit_id, is_post ? "a post" : "the turret cover", destination.x + 1, destination.y + 1);
            }

            SmartPointer<Task> move_task = new (std::nothrow)
                TaskMove(&*unit, this, 0, CAUTION_LEVEL_AVOID_ALL_DAMAGE, destination, &MoveFinishedCallback);

            TaskManager.AppendTask(*move_task);

            result = true;

        } else {
            result = false;
        }
    }

    return result;
}

/* A member of the attack reserve goes to a rally point and a member of the defense reserve to a repair shop. Without
 * one, and for every other owner, the unit goes home.
 */
bool TaskMoveHome::Execute(UnitInfo& unit_) {
    bool result;

    if (unit == unit_ && unit->IsReadyForOrders(this) && unit->speed > 0) {
        TaskAttackReserve* const attack_reserve = GetAttackReserve();
        TaskDefenseReserve* const defense_reserve = GetDefenseReserve();
        const int32_t rally = attack_reserve ? MoveToRally(*attack_reserve) : RALLY_NONE;

        if (defense_reserve && MoveToStation(*defense_reserve)) {
            result = true;

        } else if (rally == RALLY_NONE) {
            result = MoveToBase();

        } else {
            result = (rally == RALLY_MOVE);
        }

    } else {
        result = false;
    }

    return result;
}

void TaskMoveHome::RemoveSelf() {
    if (unit) {
        TaskManager.ClearUnitTasksAndRemindAvailable(&*unit);

        unit = nullptr;
        m_parent = nullptr;
        TaskManager.RemoveTask(*this);
    }
}

void TaskMoveHome::RemoveUnit(UnitInfo& unit_) {
    if (unit == unit_) {
        unit = nullptr;
        TaskManager.RemoveTask(*this);
    }
}
