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

#include "taskupgrade.hpp"

#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "task_manager.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

TaskUpgrade::TaskUpgrade(UnitInfo* unit) : TaskRepair(unit) {}

TaskUpgrade::~TaskUpgrade() {}

std::string TaskUpgrade::WriteStatusLog() const { return "Upgrade unit."; }

uint8_t TaskUpgrade::GetType() const { return TaskType_TaskUpgrade; }

bool TaskUpgrade::IsDue(UnitInfo& unit) {
    return ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_EXPERT &&
           AiPlayer_Teams[unit.team].ShouldUpgradeUnit(&unit);
}

bool TaskUpgrade::Begin(UnitInfo* unit) {
    bool result = false;

    if (IsDue(*unit)) {
        SmartPointer<TaskUpgrade> upgrade_task(new (std::nothrow) TaskUpgrade(unit));

        if (upgrade_task->SelectRepairShop()) {
            TaskManager.AppendTask(*upgrade_task);

            result = true;
        }
    }

    return result;
}

/* Whether the complex has the materials for the upgrade beside what it needs for the units that are on their way to it,
 * and the unit gets to the shop.
 */
bool TaskUpgrade::IsShopUsable(UnitInfo& shop) {
    Cargo materials;
    Cargo capacity;
    bool result = false;

    shop.GetComplex()->GetCargoInfo(materials, capacity);

    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end; ++it) {
        if ((*it).GetTeam() == m_team && (*it).GetType() == TaskType_TaskUpgrade) {
            TaskUpgrade& other = dynamic_cast<TaskUpgrade&>(*it);

            if (other.operator_unit && other.target_unit && other.target_unit != target_unit &&
                other.operator_unit->GetComplex() == shop.GetComplex() &&
                AiPlayer_Teams[m_team].ShouldUpgradeUnit(&*other.target_unit)) {
                materials.raw -= other.target_unit->GetUpgradeCost();
            }
        }
    }

    if (materials.raw >= target_unit->GetUpgradeCost()) {
        const ReachMap& reach_map = AiPlayer_Teams[m_team].GetReachMap(target_unit->GetUnitType());
        Rect bounds;

        shop.GetBounds(&bounds);

        for (int32_t x = bounds.ulx - 1; x <= bounds.lrx && !result; ++x) {
            for (int32_t y = bounds.uly - 1; y <= bounds.lry && !result; ++y) {
                result = reach_map.IsReached(*target_unit, Point(x, y));
            }
        }
    }

    return result;
}

void TaskUpgrade::SelectOperator() {}

int32_t TaskUpgrade::GetTurnsToComplete() {
    int32_t result;

    if (AiPlayer_Teams[m_team].ShouldUpgradeUnit(&*target_unit)) {
        result = target_unit->GetUpgradeCost();

    } else {
        result = 1;
    }

    return result;
}

/* Whether the unit needs nothing more, or goes back to work as there is no shop that can pay.
 */
bool TaskUpgrade::IsInPerfectCondition() {
    bool result;

    if (!operator_unit && rendezvous_blocked_turn != GameManager_TurnCounter) {
        result = !SelectRepairShop();

    } else if (AiPlayer_Teams[m_team].ShouldUpgradeUnit(&*target_unit)) {
        result = false;

    } else {
        result = target_unit->ammo >= target_unit->GetBaseValues()->GetAttribute(ATTRIB_AMMO) &&
                 TaskRepair::IsInPerfectCondition();
    }

    return result;
}

void TaskUpgrade::CreateUnit() {
    ResourceID unit_type;

    unit_type = GetRepairShopType();

    if (unit_type != INVALID_ID) {
        CreateUnitIfNeeded(unit_type);
    }
}
