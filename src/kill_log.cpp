/* Copyright (c) 2026 M.A.X. Port Team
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

#include "kill_log.hpp"

#if !defined(NDEBUG)

#include <format>
#include <string>

#include "ai.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "pathrequest.hpp"
#include "resource_manager.hpp"
#include "task.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

static std::string KillLog_Value(int32_t value) { return value < 0 ? std::string("-") : std::to_string(value); }

void KillLog_Log(UnitInfo* victim, UnitInfo* shooter, int32_t damage) {
    if (!AiLog_IsEnabled()) {
        return;
    }

    Task* task = victim->GetTask();
    Task* root = Task_GetRoot(task);
    const bool is_computer = UnitsManager_TeamInfo[victim->team].team_type == TEAM_TYPE_COMPUTER;
    std::string record = "-";

    if (is_computer) {
        SpottedUnit* spotted_unit = AiPlayer_Teams[victim->team].FindSpottedUnit(shooter);

        record = spotted_unit ? std::format("at [{},{}]", spotted_unit->GetLastPositionX() + 1,
                                            spotted_unit->GetLastPositionY() + 1)
                              : std::string("none");
    }

    AILOG(log, "Kill: {} id {} team {} at [{},{}], hits {}, order {}, task {}, root {}.",
          ResourceManager_GetUnit(victim->GetUnitType()).GetSingularName().data(), victim->GetId(), victim->team,
          victim->grid_x + 1, victim->grid_y + 1, victim->hits, UnitsManager_Orders[victim->GetOrder()],
          task ? task->WriteStatusLog() : std::string("none"),
          root ? std::string(Task_GetName(root)) : std::string("none"));

    AILOG_LOG(log, "Shot by {} id {} team {} at [{},{}], damage {}, seen {}, record {}.",
              ResourceManager_GetUnit(shooter->GetUnitType()).GetSingularName().data(), shooter->GetId(), shooter->team,
              shooter->grid_x + 1, shooter->grid_y + 1, damage, shooter->IsVisibleToTeam(victim->team) ? "yes" : "no",
              record);

    if (is_computer && !(victim->flags & STATIONARY)) {
        const int32_t caution_level = Ai_DetermineCautionLevel(victim);
        const Point site(victim->grid_x, victim->grid_y);
        const int32_t cached = AiPlayer_Teams[victim->team].GetCachedDamagePotential(victim, site, caution_level);
        const int32_t unmasked = AiPlayer_Teams[victim->team].GetUnmaskedDamagePotential(victim, site, caution_level);

        AILOG_LOG(log, "Predicted damage, caution {}: cached {}, unmasked {}.",
                  PathRequest_CautionLevels[caution_level], KillLog_Value(cached), KillLog_Value(unmasked));

        const int32_t model = AiPlayer_Teams[victim->team].GetModelDamagePotential(victim, site, caution_level);

        AILOG_LOG(log, "Model damage, caution {}: {}.", PathRequest_CautionLevels[caution_level], KillLog_Value(model));
    }
}

#endif /* !defined(NDEBUG) */
