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

#include "access.hpp"
#include "accessmap.hpp"
#include "ai.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "task_manager.hpp"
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
 * or, if there is none, next to the area's buildings under their turret cover.
 */
bool TaskMoveHome::Execute(UnitInfo& unit_) {
    bool result;

    if (unit == unit_ && unit->IsReadyForOrders(this) && unit->speed > 0) {
        TaskDefenseReserve* const reserve = GetDefenseReserve();
        const int32_t area = reserve ? reserve->GetHomeArea(*unit) : -1;
        const World* world = ResourceManager_GetActiveWorld();
        AccessMap map1(world);
        AccessMap map2(world);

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

        {
            Point destination(unit->grid_x, unit->grid_y);
            Point site;
            auto info_map = AiPlayer_Teams[m_team].GetInfoMap();
            int32_t safety;
            int32_t maximum_safety = map1(unit->grid_x, unit->grid_y);
            int32_t distance;
            int32_t minimum_distance = 0;
            const bool is_home = (area >= 0) ? reserve->IsInsideArea(area, destination) : maximum_safety > 0;
            bool is_post = false;

            // a unit in its base zone stays put unless its cell is dangerous or wanted for construction, as moving
            // costs a unit that cannot move and fire its shots
            if (is_home && !(info_map[destination.x][destination.y] & INFO_MAP_CLEAR_OUT_ZONE) &&
                !Ai_IsDangerousLocation(&*unit, destination, CAUTION_LEVEL_AVOID_ALL_DAMAGE)) {
                return false;
            }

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
                    AILOG(log, "Move home: {} {} to {} at [{},{}].",
                          ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data(), unit->unit_id,
                          is_post ? "a post" : "the turret cover", destination.x + 1, destination.y + 1);
                }

                SmartPointer<Task> move_task = new (std::nothrow)
                    TaskMove(&*unit, this, 0, CAUTION_LEVEL_AVOID_ALL_DAMAGE, destination, &MoveFinishedCallback);

                TaskManager.AppendTask(*move_task);

                result = true;

            } else {
                result = false;
            }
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
