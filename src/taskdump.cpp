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

#include "taskdump.hpp"

#include "access.hpp"
#include "accessmap.hpp"
#include "ai.hpp"
#include "ailog.hpp"
#include "path.hpp"
#include "pathfill.hpp"
#include "resource_manager.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

TaskDump::TaskDump(TaskTransport* task_transport, TaskMove* task_move_, UnitInfo* transporter)
    : Task(task_move_->GetTeam(), task_transport, task_move_->GetPriority()),
      transporter_unit(transporter),
      task_move(task_move_) {}

TaskDump::~TaskDump() {}

/* Marks the cells the transporter reaches without damage. Its own cell is the start even when it is dangerous, as for
 * a path request.
 */
void TaskDump::FillReachableCells(AccessMap& map) {
    const Point position(transporter_unit->grid_x, transporter_unit->grid_y);
    PathFill filler(map);

    map.Init(&*transporter_unit, AccessModifier_EnemySameClassBlocks, CAUTION_LEVEL_AVOID_ALL_DAMAGE);

    if (!(map(position.x, position.y) & 0x1F)) {
        map(position.x, position.y) = 1;
    }

    filler.Fill(position);
}

/* Whether the transporter reaches the site, or for a transporter that is no aircraft a cell next to it.
 */
bool TaskDump::IsReachable(const AccessMap& map, Point site) const {
    const int32_t reach = (transporter_unit->flags & MOBILE_AIR_UNIT) ? 0 : 1;
    const int32_t first_x = std::max(site.x - reach, 0);
    const int32_t last_x = std::min(site.x + reach, ResourceManager_MapSize.x - 1);
    const int32_t first_y = std::max(site.y - reach, 0);
    const int32_t last_y = std::min(site.y + reach, ResourceManager_MapSize.y - 1);

    for (int32_t grid_x = first_x; grid_x <= last_x; ++grid_x) {
        for (int32_t grid_y = first_y; grid_y <= last_y; ++grid_y) {
            if (map(grid_x, grid_y) & 0x20) {
                return true;
            }
        }
    }

    return false;
}

/* The nearest cell, ring by ring around the transporter, where the passenger can stand out of next turn's fire and
 * that the transporter reaches. One fill answers every cell, so the search ends in this call. Without a cell the task
 * waits for the next turn.
 */
void TaskDump::Search() {
    AccessMap reachable(ResourceManager_GetActiveWorld());
    SmartPointer<UnitInfo> passenger(task_move->GetPassenger());
    Rect bounds;
    Point site(transporter_unit->grid_x - 1, transporter_unit->grid_y + 1);
    int32_t steps_limit = 2;
    int32_t steps_counter = 2;
    int32_t direction = 0;
    bool keep_searching = false;

    AILOG(log, "Dump {}: search for position.",
          ResourceManager_GetUnit(passenger->GetUnitType()).GetSingularName().data());

    rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    FillReachableCells(reachable);

    for (;;) {
        if (--steps_counter < 0) {
            direction += 2;

            if (direction >= 8) {
                if (!keep_searching) {
                    break;
                }

                steps_limit += 2;
                keep_searching = false;

                direction = 0;
                site += Point(-1, 1);
            }

            steps_counter = steps_limit;
        }

        site += DIRECTION_OFFSETS[direction];

        if (Access_IsInsideBounds(&bounds, &site)) {
            keep_searching = true;

            if (Access_IsAccessible(passenger->GetUnitType(), m_team, site.x, site.y,
                                    AccessModifier_EnemySameClassBlocks) &&
                !Ai_IsDangerousLocation(&*passenger, site, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE) &&
                IsReachable(reachable, site)) {
                AILOG_LOG(log, "Position [{},{}].", site.x + 1, site.y + 1);

                task_move->SetDestination(site);
                RemoveTask();

                return;
            }
        }
    }

    AILOG_LOG(log, "No position, waiting for the next turn.");
}

void TaskDump::RemoveTask() {
    transporter_unit->RemoveTask(this);
    transporter_unit = nullptr;
    task_move = nullptr;
    m_parent = nullptr;
    TaskManager.RemoveTask(*this);
}

std::string TaskDump::WriteStatusLog() const {
    if (task_move == nullptr) {
        return "Dump unit task, null move.";
    } else if (task_move->GetPassenger()) {
        return std::string("Find a place to unload ") +
               ResourceManager_GetUnit(task_move->GetPassenger()->GetUnitType()).GetSingularName().data();
    } else {
        return "Dump unit task, null unit.";
    }
}

uint8_t TaskDump::GetType() const { return TaskType_TaskDump; }

void TaskDump::Init() {
    transporter_unit->AddTask(this);

    Search();
}

/* A search that found no cell ends at the next turn start, and the transport plans its move again.
 */
void TaskDump::BeginTurn() {
    if (transporter_unit != nullptr) {
        RemoveTask();
    }
}

void TaskDump::RemoveSelf() {
    if (transporter_unit != nullptr) {
        TaskManager.ClearUnitTasksAndRemindAvailable(&*transporter_unit);
    }

    transporter_unit = nullptr;
    task_move = nullptr;
    m_parent = nullptr;
    TaskManager.RemoveTask(*this);
}

void TaskDump::RemoveUnit(UnitInfo& unit_) {
    if (transporter_unit == &unit_ || (task_move && task_move->GetPassenger() == &unit_)) {
        RemoveTask();
    }
}
