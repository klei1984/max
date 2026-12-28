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

#include "taskplacemines.hpp"

#include "access.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "resource_manager.hpp"
#include "task_manager.hpp"
#include "taskgetmaterials.hpp"
#include "taskmove.hpp"
#include "taskobtainunits.hpp"
#include "transportermap.hpp"
#include "units_manager.hpp"

void TaskPlaceMines::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    dynamic_cast<TaskPlaceMines*>(task)->MoveFinished(*unit, result);
}

/* A layer that arrived goes on with its work. The cell of a layer that found no way leaves the mine field plan, and the
 * layer looks for another.
 */
void TaskPlaceMines::MoveFinished(UnitInfo& unit, char result) {
    Point site;
    const bool has_site = TakeSite(unit, site);

    if (result == TASKMOVE_RESULT_SUCCESS) {
        Task_RemindMoveFinished(&unit);

    } else if (result == TASKMOVE_RESULT_BLOCKED && has_site) {
        auto info_map = AiPlayer_Teams[m_team].GetInfoMap();

        AILOG(log, "Place mines: {} at [{},{}] found no way to [{},{}], the cell leaves the plan.",
              ResourceManager_GetUnit(unit.GetUnitType()).GetId(), unit.grid_x + 1, unit.grid_y + 1, site.x + 1,
              site.y + 1);

        if (info_map) {
            info_map[site.x][site.y] &= ~INFO_MAP_MINE_FIELD;

            Task_RemindMoveFinished(&unit);
        }
    }
}

/* Notes the cell the layer is sent to.
 */
void TaskPlaceMines::SetSite(UnitInfo& unit, Point site) {
    Point previous_site;

    TakeSite(unit, previous_site);

    layer_sites.push_back(LayerSite{unit.GetId(), site});
}

/* Takes the cell the layer was sent to out of the notes. False when the layer was sent nowhere.
 */
bool TaskPlaceMines::TakeSite(UnitInfo& unit, Point& site) {
    bool result = false;

    for (size_t index = 0; index < layer_sites.size() && !result; ++index) {
        if (layer_sites[index].unit_id == unit.GetId()) {
            site = layer_sites[index].site;

            layer_sites.erase(layer_sites.begin() + index);

            result = true;
        }
    }

    return result;
}

/* The nearest cell of the mine field plan on the layer's surface that the layer reaches, on its own or carried by an
 * air transport. Planned cells that it does not reach leave the plan, which then marks other cells. A layer that may
 * not stay where it stands judges no cell.
 */
bool TaskPlaceMines::FindSite(UnitInfo& unit, uint8_t** info_map, Point& site) {
    const int32_t surface_type = (unit.GetUnitType() == MINELAYR) ? SURFACE_TYPE_LAND : SURFACE_TYPE_WATER;
    const bool is_amphibious = ResourceManager_GetUnit(unit.GetUnitType()).GetLandType() & SURFACE_TYPE_WATER;
    TransporterMap map(&unit, AccessModifier_EnemySameClassBlocks, CAUTION_LEVEL_AVOID_ALL_DAMAGE,
                       is_amphibious ? INVALID_ID : AIRTRANS);
    int32_t minimum_distance{INT32_MAX};
    int32_t dropped_cells = 0;
    bool result = false;

    AILOG(log, "Place mines: {} at [{},{}] looks for a cell.", ResourceManager_GetUnit(unit.GetUnitType()).GetId(),
          unit.grid_x + 1, unit.grid_y + 1);

    if (map.Search(Point(unit.grid_x, unit.grid_y))) {
        for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
            for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
                if ((info_map[x][y] & INFO_MAP_MINE_FIELD) && !(info_map[x][y] & INFO_MAP_CLEAR_OUT_ZONE) &&
                    Access_GetSurfaceType(x, y) == surface_type) {
                    if (map.Search(Point(x, y))) {
                        const int32_t distance = Access_GetApproximateDistance(unit.grid_x - x, unit.grid_y - y);

                        if (!result || distance < minimum_distance) {
                            site.x = x;
                            site.y = y;

                            result = true;

                            minimum_distance = distance;
                        }

                    } else {
                        info_map[x][y] &= ~INFO_MAP_MINE_FIELD;

                        ++dropped_cells;
                    }
                }
            }
        }
    }

    if (dropped_cells > 0) {
        AILOG_LOG(log, "{} planned cells out of reach leave the plan.", dropped_cells);
    }

    if (result) {
        AILOG_LOG(log, "Cell [{},{}].", site.x + 1, site.y + 1);

    } else {
        AILOG_LOG(log, "No cell.");
    }

    return result;
}

TaskPlaceMines::TaskPlaceMines(uint16_t team_) : Task(team_, nullptr, TASK_PRIORITY_FRONTIER) {
    mine_layer_count = 0;
    sea_mine_layer_count = 0;
}

TaskPlaceMines::~TaskPlaceMines() {}

bool TaskPlaceMines::IsUnitUsable(UnitInfo& unit) {
    return unit.GetUnitType() == MINELAYR || unit.GetUnitType() == SEAMNLYR;
}

std::string TaskPlaceMines::WriteStatusLog() const { return "Place mines"; }

Rect* TaskPlaceMines::GetBounds(Rect* bounds) {
    auto info_map = AiPlayer_Teams[m_team].GetInfoMap();

    if (info_map) {
        for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
            for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
                if (info_map[x][y] & INFO_MAP_MINE_FIELD) {
                    bounds->ulx = x;
                    bounds->uly = y;
                    bounds->lrx = x + 1;
                    bounds->lry = y + 1;

                    return bounds;
                }
            }
        }
    }

    return Task::GetBounds(bounds);
}

uint8_t TaskPlaceMines::GetType() const { return TaskType_TaskPlaceMines; }

bool TaskPlaceMines::IsNeeded() {
    bool has_mine_layer = false;
    bool has_sea_mine_layer = false;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == MINELAYR) {
            has_mine_layer = true;

        } else {
            has_sea_mine_layer = true;
        }
    }

    return !has_mine_layer || !has_sea_mine_layer;
}

void TaskPlaceMines::AddUnit(UnitInfo& unit) {
    units.PushBack(unit);
    unit.AddTask(this);

    if (unit.GetUnitType() == MINELAYR) {
        mine_layer_count = 0;

    } else {
        sea_mine_layer_count = 0;
    }

    Task_RemindMoveFinished(&unit);
}

void TaskPlaceMines::BeginTurn() {
    bool has_mine_layer = mine_layer_count > 0;
    bool has_sea_mine_layer = sea_mine_layer_count > 0;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == MINELAYR) {
            has_mine_layer = true;

        } else {
            has_sea_mine_layer = true;
        }
    }

    if (!has_mine_layer || !has_sea_mine_layer) {
        SmartPointer<TaskObtainUnits> obtain_unit_task(new (std::nothrow) TaskObtainUnits(this, DeterminePosition()));

        if (!has_mine_layer) {
            obtain_unit_task->AddUnit(MINELAYR);
            ++mine_layer_count;
        }

        if (!has_sea_mine_layer) {
            obtain_unit_task->AddUnit(SEAMNLYR);
            ++sea_mine_layer_count;
        }

        TaskManager.AppendTask(*obtain_unit_task);
    }

    EndTurn();
}

void TaskPlaceMines::EndTurn() {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if (Execute(*it)) {
            return;
        }
    }
}

/* A layer lays a mine on each cell of the plan that it reaches. Its laying ends before any other step, so that it lays
 * no mines on its way.
 */
bool TaskPlaceMines::Execute(UnitInfo& unit) {
    bool result;

    if (unit.IsReadyForOrders(this)) {
        if (Task_ClearLayingState(unit)) {
            result = true;

        } else if (unit.speed > 0) {
            if (Task_RetreatFromDanger(this, &unit, CAUTION_LEVEL_AVOID_ALL_DAMAGE)) {
                result = true;

            } else if (unit.storage > 0) {
                auto info_map = AiPlayer_Teams[m_team].GetInfoMap();

                if (info_map) {
                    if (info_map[unit.grid_x][unit.grid_y] & INFO_MAP_MINE_FIELD) {
                        if (GameManager_IsActiveTurn(m_team)) {
                            UnitsManager_SetNewOrder(&unit, ORDER_REQUEST_COMMAND, ORDER_LAY_MINE,
                                                     ORDER_STATE_PLACING_MINES);

                            info_map[unit.grid_x][unit.grid_y] &= ~INFO_MAP_MINE_FIELD;
                        }

                        result = true;

                    } else {
                        Point site;

                        if (FindSite(unit, info_map, site)) {
                            SetSite(unit, site);

                            SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                                &unit, this, 0, CAUTION_LEVEL_AVOID_ALL_DAMAGE, site, &MoveFinishedCallback));

                            TaskManager.AppendTask(*move_task);

                            result = true;

                        } else {
                            result = false;
                        }
                    }

                } else {
                    result = false;
                }

            } else {
                SmartPointer<Task> get_materials_task(new (std::nothrow) TaskGetMaterials(
                    this, &unit, unit.GetBaseValues()->GetAttribute(ATTRIB_STORAGE)));

                TaskManager.AppendTask(*get_materials_task);

                result = true;
            }

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void TaskPlaceMines::RemoveSelf() {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        TaskManager.ClearUnitTasksAndRemindAvailable(it->Get());
    }

    units.Clear();
    layer_sites.clear();

    m_parent = nullptr;

    TaskManager.RemoveTask(*this);
}

void TaskPlaceMines::RemoveUnit(UnitInfo& unit) {
    Point site;

    TakeSite(unit, site);

    units.Remove(unit);
}
