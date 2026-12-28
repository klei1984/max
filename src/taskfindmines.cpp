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

#include "taskfindmines.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

#include "access.hpp"
#include "ai.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "hash.hpp"
#include "resource_manager.hpp"
#include "task_manager.hpp"
#include "taskmove.hpp"
#include "taskobtainunits.hpp"
#include "taskwaittoattack.hpp"
#include "transportermap.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "zonewalker.hpp"

/* The turns for which the launcher skips a blast site that it found no way to.
 */
static constexpr int32_t TaskFindMines_SkipTurns{10};

/* Whether the unit clears mines with blasts: a mobile land or sea unit with an area attack.
 */
static bool TaskFindMines_IsBlastLauncher(UnitInfo& unit) {
    UnitValues* const values = unit.GetBaseValues();

    return (unit.flags & (MOBILE_LAND_UNIT | MOBILE_SEA_UNIT)) && !(unit.flags & MOBILE_AIR_UNIT) &&
           values->GetAttribute(ATTRIB_ATTACK_RADIUS) > 0 && values->GetAttribute(ATTRIB_ATTACK) > 0 &&
           values->GetAttribute(ATTRIB_ROUNDS) > 0;
}

/* The distance from a blast site within which the unit moves to fire at it: one cell inside its range.
 */
static int32_t TaskFindMines_GetApproach(UnitInfo& unit) {
    return std::max(unit.GetBaseValues()->GetAttribute(ATTRIB_RANGE) - 1, 0);
}

/* Whether the unit fires at the site from where it stands, or reaches a cell of the map within its approach to the
 * site.
 */
static bool TaskFindMines_IsBlastSiteReached(UnitInfo& unit, Point site, TransporterMap& map) {
    bool result = Access_IsWithinAttackRange(&unit, site.x, site.y, unit.GetBaseValues()->GetAttribute(ATTRIB_RANGE));

    if (!result) {
        ZoneWalker walker(site, TaskFindMines_GetApproach(unit));

        do {
            result = map.Search(*walker.GetCurrentLocation());
        } while (!result && walker.FindNext());
    }

    return result;
}

TaskFindMines::TaskFindMines(uint16_t team_, Point point_)
    : TaskAbstractSearch(team_, nullptr, TASK_PRIORITY_FIND_MINES, point_) {}

TaskFindMines::~TaskFindMines() {}

std::string TaskFindMines::WriteStatusLog() const { return "Look for enemy land/sea mines"; }

uint8_t TaskFindMines::GetType() const { return TaskType_TaskFindMines; }

/* The task's first surveyor, otherwise the surveyor a request of the task would take: the team's surveyor nearest to
 * the task's point that a request may take. nullptr when there is none.
 */
UnitInfo* TaskFindMines::FindSurveyor() {
    UnitInfo* result = nullptr;

    if (units.GetCount() > 0) {
        result = units.Begin()->Get();

    } else {
        int32_t minimum_distance = INT32_MAX;

        for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
             it != it_end; ++it) {
            if ((*it).GetUnitType() == SURVEYOR &&
                TaskObtainUnits::IsCandidate(it->Get(), m_team, GetPriority(), false)) {
                const int32_t distance = Access_GetApproximateDistance(point.x - (*it).grid_x, point.y - (*it).grid_y);

                if (!result || distance < minimum_distance) {
                    result = it->Get();
                    minimum_distance = distance;
                }
            }
        }
    }

    return result;
}

/* A suspected mine cell out of the team's kill zones: a surveyor does not search where other danger is.
 */
bool TaskFindMines::IsSearchSite(Point site) {
    return AiPlayer_Teams[m_team].GetMineMapEntry(site) > 0 && !AiPlayer_Teams[m_team].GetKillZones().IsKillZone(site);
}

/* The search sites that are safe and accessible for a surveyor and that the surveyor of FindSurveyor() reaches.
 * Without such a surveyor, the safe and accessible ones. Counted once per turn, and again after a failed search.
 */
int32_t TaskFindMines::CountSearchSites() {
    if (search_sites_turn != GameManager_TurnCounter) {
        UnitInfo* const unit = FindSurveyor();
        int8_t** const mine_map = AiPlayer_Teams[m_team].GetMineMap();
        int16_t** const damage_potential_map =
            unit ? AiPlayer_Teams[m_team].GetDamagePotentialMap(unit, CAUTION_LEVEL_AVOID_ALL_DAMAGE)
                 : AiPlayer_Teams[m_team].GetDamagePotentialMap(SURVEYOR, CAUTION_LEVEL_AVOID_ALL_DAMAGE);
        std::unique_ptr<TransporterMap> map;

        search_sites = 0;
        search_sites_turn = GameManager_TurnCounter;

        if (unit) {
            const bool is_amphibious = ResourceManager_GetUnit(unit->GetUnitType()).GetLandType() & SURFACE_TYPE_WATER;

            map = std::make_unique<TransporterMap>(unit, 1, CAUTION_LEVEL_AVOID_ALL_DAMAGE,
                                                   is_amphibious ? INVALID_ID : AIRTRANS);
        }

        if (damage_potential_map && mine_map) {
            for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
                for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
                    if (IsSearchSite(Point(x, y)) && damage_potential_map[x][y] <= 0 &&
                        Access_IsAccessible(SURVEYOR, m_team, x, y, AccessModifier_EnemySameClassBlocks) &&
                        (!map || map->Search(Point(x, y)))) {
                        ++search_sites;
                    }
                }
            }
        }

        AILOG(log, "Find mines: {} sites to search.", search_sites);
    }

    return search_sites;
}

void TaskFindMines::BeginTurn() {
    AILOG(log, "Find mines: begin turn");

    if (units.GetCount() > 0 && requestors == 0) {
        const uint32_t valuable_sites = std::sqrt(CountSearchSites()) * 0.25;

        if (units.GetCount() < valuable_sites) {
            ++requestors;

            ObtainUnit();
        }
    }

    for (auto it = skipped_sites.begin(); it != skipped_sites.end();) {
        if (GameManager_TurnCounter >= it->turn + TaskFindMines_SkipTurns) {
            it = skipped_sites.erase(it);

        } else {
            ++it;
        }
    }

    RecruitLauncher();

    TaskAbstractSearch::BeginTurn();
}

void TaskFindMines::EndTurn() {
    TaskAbstractSearch::EndTurn();

    if (launcher && launcher->IsReadyForOrders(this)) {
        Task_RemindMoveFinished(&*launcher);
    }
}

void TaskFindMines::AddUnit(UnitInfo& unit) {
    if (TaskFindMines_IsBlastLauncher(unit)) {
        AILOG(log, "Find mines: add {}.", ResourceManager_GetUnit(unit.GetUnitType()).GetId());

        launcher = unit;
        unit.AddTask(this);

        Task_RemindMoveFinished(&unit);

    } else {
        TaskAbstractSearch::AddUnit(unit);
    }
}

void TaskFindMines::RemoveUnit(UnitInfo& unit) {
    if (launcher == unit) {
        launcher = nullptr;

    } else {
        TaskAbstractSearch::RemoveUnit(unit);
    }
}

void TaskFindMines::RemoveSelf() {
    ReleaseLauncher();

    TaskAbstractSearch::RemoveSelf();
}

void TaskFindMines::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    if (result == TASKMOVE_RESULT_SUCCESS || result == TASKMOVE_RESULT_ALREADY_IN_RANGE) {
        Task_RemindMoveFinished(unit, true);

    } else if (result == TASKMOVE_RESULT_BLOCKED) {
        TaskFindMines* const find_mines = dynamic_cast<TaskFindMines*>(task);

        if (find_mines && find_mines->launcher == unit) {
            find_mines->SkipBlastSite();
        }
    }
}

bool TaskFindMines::IsBlastSafe(Point center, int32_t radius) {
    ZoneWalker walker(center, radius);
    bool result = true;

    do {
        SmartList<UnitInfo>* const units_at_position = Hash_MapHash[*walker.GetCurrentLocation()];

        if (units_at_position) {
            for (auto it = units_at_position->Begin(), it_end = units_at_position->End(); it != it_end && result;
                 ++it) {
                result = (*it).team != m_team && (*it).team != PLAYER_TEAM_ALIEN;
            }
        }
    } while (result && walker.FindNext());

    return result;
}

bool TaskFindMines::IsMineCleared(UnitInfo& unit, Point center, Point cell) {
    const ResourceID mine_type =
        (ResourceManager_GetUnit(SEAMINE).GetLandType() & Access_GetSurfaceType(cell.x, cell.y)) ? SEAMINE : LANDMINE;
    UnitValues* const mine_values = UnitsManager_TeamInfo[m_team].team_units->GetBaseUnitValues(mine_type);
    const int32_t distance = Access_GetApproximateDistance(cell.x - center.x, cell.y - center.y);

    return Access_IsValidAttackTarget(unit.GetUnitType(), mine_type, center) &&
           UnitsManager_GetAttackDamage(unit.GetUnitType(), unit.GetBaseValues(), mine_type, mine_values, distance) >=
               mine_values->GetAttribute(ATTRIB_HITS);
}

bool TaskFindMines::IsSkipped(Point site) const {
    bool result = false;

    for (size_t i = 0; i < skipped_sites.size() && !result; ++i) {
        result = skipped_sites[i].site == site;
    }

    return result;
}

bool TaskFindMines::FindBlastSite(UnitInfo& unit, Point* site) {
    AiPlayer& player = AiPlayer_Teams[m_team];
    int8_t** const mine_map = player.GetMineMap();
    const int32_t radius = unit.GetBaseValues()->GetAttribute(ATTRIB_ATTACK_RADIUS);
    TransporterMap map(&unit, 0x01, CAUTION_LEVEL_AVOID_ALL_DAMAGE);
    int32_t minimum_distance = INT32_MAX;
    bool result = false;

    if (mine_map) {
        for (int32_t grid_x = 0; grid_x < ResourceManager_MapSize.x; ++grid_x) {
            for (int32_t grid_y = 0; grid_y < ResourceManager_MapSize.y; ++grid_y) {
                const Point cell(grid_x, grid_y);

                if (mine_map[grid_x][grid_y] > 0) {
                    const int32_t distance = Access_GetSquaredDistance(&unit, cell);

                    if (distance < minimum_distance && !IsSkipped(cell) && IsMineCleared(unit, cell, cell) &&
                        IsBlastSafe(cell, radius) && TaskFindMines_IsBlastSiteReached(unit, cell, map)) {
                        *site = cell;
                        minimum_distance = distance;
                        result = true;
                    }
                }
            }
        }
    }

    return result;
}

void TaskFindMines::SkipBlastSite() {
    if (blast_site.x >= 0) {
        AILOG(log, "Find mines: no way to blast [{},{}], skipped for {} turns.", blast_site.x + 1, blast_site.y + 1,
              TaskFindMines_SkipTurns);

        skipped_sites.push_back({blast_site, GameManager_TurnCounter});

        blast_site = Point(-1, -1);
    }

    ReleaseLauncher();
}

void TaskFindMines::RecruitLauncher() {
    if (!launcher) {
        UnitInfo* best_unit = nullptr;
        int32_t minimum_distance = INT32_MAX;
        Point site;

        for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
             it != it_end; ++it) {
            if (TaskFindMines_IsBlastLauncher(*it) && (*it).ammo > 0 &&
                Task_IsRecruitable(it->Get(), m_team, GetPriority())) {
                const int32_t distance = Access_GetSquaredDistance(it->Get(), point);

                if (distance < minimum_distance) {
                    best_unit = it->Get();
                    minimum_distance = distance;
                }
            }
        }

        if (best_unit && FindBlastSite(*best_unit, &site)) {
            AILOG(log, "Find mines: recruit {} to blast [{},{}].",
                  ResourceManager_GetUnit(best_unit->GetUnitType()).GetId(), site.x + 1, site.y + 1);

            best_unit->RemoveTasks();

            AddUnit(*best_unit);
        }
    }
}

void TaskFindMines::ReleaseLauncher() {
    if (launcher) {
        SmartPointer<UnitInfo> unit(launcher);

        launcher = nullptr;

        TaskManager.ClearUnitTasksAndRemindAvailable(&*unit);
    }
}

void TaskFindMines::Blast(UnitInfo& unit, Point site) {
    AiPlayer& player = AiPlayer_Teams[m_team];
    ZoneWalker walker(site, unit.GetBaseValues()->GetAttribute(ATTRIB_ATTACK_RADIUS));

    AILOG(log, "Find mines: {} blasts [{},{}].", ResourceManager_GetUnit(unit.GetUnitType()).GetId(), site.x + 1,
          site.y + 1);

    Ai_SetReactionState(AI_REACTION_STATE_ANIMATIONS_ACTIVE);

    UnitsManager_SetNewOrder(&unit, ORDER_REQUEST_COMMAND, ORDER_FIRE, ORDER_STATE_INIT, {.fire_on = site});

    do {
        const Point cell = *walker.GetCurrentLocation();

        if (player.GetMineMapEntry(cell) > 0 && IsMineCleared(unit, site, cell)) {
            player.MarkMineMapPoint(cell);
        }
    } while (walker.FindNext());
}

bool TaskFindMines::ExecuteLauncher(UnitInfo& unit) {
    Point site;
    bool result;

    if (!unit.IsReadyForOrders(this)) {
        result = false;

    } else if (Task_RetreatFromDanger(this, &unit, CAUTION_LEVEL_AVOID_ALL_DAMAGE)) {
        result = true;

    } else if (unit.ammo > 0 && FindBlastSite(unit, &site)) {
        const int32_t range = unit.GetBaseValues()->GetAttribute(ATTRIB_RANGE);
        const int32_t approach = TaskFindMines_GetApproach(unit);

        if (Access_IsWithinAttackRange(&unit, site.x, site.y, range)) {
            if (unit.shots == 0 || !GameManager_IsActiveTurn(m_team)) {
                result = false;

            } else if (unit.delayed_reaction || Ai_GetReactionState() == AI_REACTION_STATE_ANIMATIONS_ACTIVE) {
                SmartPointer<Task> wait_to_attack_task(new (std::nothrow) TaskWaitToAttack(&unit));

                TaskManager.AppendTask(*wait_to_attack_task);

                result = true;

            } else {
                Blast(unit, site);

                result = true;
            }

        } else if (unit.speed > 0 && Access_GetSquaredDistance(&unit, site) > approach * approach) {
            SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                &unit, this, approach * approach, CAUTION_LEVEL_AVOID_ALL_DAMAGE, site, &MoveFinishedCallback));

            blast_site = site;

            TaskManager.AppendTask(*move_task);

            result = true;

        } else {
            result = false;
        }

    } else {
        AILOG(log, "Find mines: release {}.", ResourceManager_GetUnit(unit.GetUnitType()).GetId());

        ReleaseLauncher();

        result = true;
    }

    return result;
}

bool TaskFindMines::Execute(UnitInfo& unit) {
    bool result;

    AILOG(log, "Find mines: move finished.");

    if (launcher == unit) {
        result = ExecuteLauncher(unit);

    } else if (unit.IsReadyForOrders(this) && unit.speed) {
        FindDestination(unit, 1);

        result = true;

    } else {
        AILOG_LOG(log, "Not ready for orders.");

        result = false;
    }

    return result;
}

/* A failed search counts the sites again before the task asks for another surveyor.
 */
void TaskFindMines::OnUnitReleased(UnitInfo& unit) {
    search_sites_turn = -1;

    TaskAbstractSearch::OnUnitReleased(unit);
}

/* Only while a surveyor reaches a suspected mine cell, so that a surveyor is not taken and released again and again.
 */
bool TaskFindMines::IsUnitWanted() { return CountSearchSites() > 0; }

bool TaskFindMines::IsVisited(UnitInfo& unit, Point site) { return !IsSearchSite(site); }

void TaskFindMines::ObtainUnit() {
    SmartPointer<TaskObtainUnits> obtain_units_task = new (std::nothrow) TaskObtainUnits(this, point);

    obtain_units_task->AddUnit(SURVEYOR);

    TaskManager.AppendTask(*obtain_units_task);
}
