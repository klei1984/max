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

#include "defense_manager.hpp"

#include "aiplayer.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "task_manager.hpp"
#include "taskreload.hpp"
#include "taskrepair.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

static DefenseDemand* DefenseManager_GetLargestDemand(std::vector<DefenseDemand>& demands) {
    DefenseDemand* result = nullptr;

    for (DefenseDemand& demand : demands) {
        if (demand.lack > 0 && (!result || demand.lack > result->lack)) {
            result = &demand;
        }
    }

    return result;
}

/* The largest demand that a unit of the type helps with and the share that it takes on there, or none.
 */
static DefenseDemand* DefenseManager_FindDemand(std::vector<DefenseDemand>& demands, ResourceID unit_type,
                                                UnitValues* values, int32_t percent, int32_t& share) {
    DefenseDemand* result = nullptr;

    share = 0;

    for (DefenseDemand& demand : demands) {
        if (demand.lack > 0 && (!result || demand.lack > result->lack)) {
            const int32_t demand_share = demand.threats->GetShare(unit_type, values, demand.kinds, percent);

            if (demand_share > 0) {
                result = &demand;
                share = demand_share;
            }
        }
    }

    return result;
}

/* The weight of a type times the thousandths of the threats that one unit takes on, at least 1 for any share.
 */
static uint16_t DefenseManager_GetWeight(int64_t weight, int32_t share) {
    return static_cast<uint16_t>((weight * share * 1000 + CombatForce::FullShare - 1) / CombatForce::FullShare);
}

DefenseManager::DefenseManager() {}

DefenseManager::~DefenseManager() {}

void DefenseManager::ClearUnitsList() {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        TaskManager.ClearUnitTasksAndRemindAvailable(it->Get());
    }

    units.Clear();
    requests.Clear();
}

/* The types of the units that the manager's requests still wait for. A request that waits for none is done.
 */
std::vector<ResourceID> DefenseManager::GetOrderedTypes() {
    std::vector<ResourceID> result;

    for (auto it = requests.Begin(), it_end = requests.End(); it != it_end; ++it) {
        const std::vector<ResourceID> unit_types = (*it).GetUnitTypes();

        if (unit_types.empty()) {
            requests.Remove(*it);

        } else {
            result.insert(result.end(), unit_types.begin(), unit_types.end());
        }
    }

    return result;
}

bool DefenseManager::HasRule(ResourceID unit_type) const { return weight_table.GetWeight(unit_type) != 0; }

void DefenseManager::AddUnit(UnitInfo* unit) { units.PushBack(*unit); }

bool DefenseManager::RemoveUnit(UnitInfo* unit) {
    bool result;

    if (units.Find(*unit) != units.End()) {
        units.Remove(*unit);

        result = true;

    } else {
        result = false;
    }

    return result;
}

SmartList<UnitInfo>& DefenseManager::GetUnits() { return units; }

void DefenseManager::AddRule(uint16_t team, ResourceID unit_type, int32_t weight) {
    weight_table.SetTeam(team);
    weight_table.Add(unit_type, static_cast<uint16_t>(weight));
}

bool DefenseManager::HasRequest(const Task* task) const {
    bool result = false;

    for (auto it = requests.Begin(), it_end = requests.End(); it != it_end; ++it) {
        if (it->Get() == task) {
            result = true;
        }
    }

    return result;
}

/* What one unit of each type of the table takes on of the demand's threats. A type that stands still, that regenerates
 * or that the mission leaves no time to build takes on nothing.
 */
std::vector<int32_t> DefenseManager::GetShares(const DefenseDemand& demand, int32_t percent, uint16_t team) const {
    TeamUnits* const team_units = UnitsManager_TeamInfo[team].team_units;
    const int32_t turns_till_mission_end = Task_EstimateTurnsTillMissionEnd();
    std::vector<int32_t> result(weight_table.GetCount(), 0);

    for (uint32_t i = 0; i < weight_table.GetCount(); ++i) {
        const ResourceID unit_type = weight_table[i].unit_type;

        SDL_assert(unit_type != INVALID_ID);

        UnitValues* const unit_values = team_units->GetCurrentUnitValues(unit_type);

        if (unit_values->GetAttribute(ATTRIB_TURNS) <= turns_till_mission_end &&
            unit_values->GetAttribute(ATTRIB_SPEED) > 0 &&
            !(ResourceManager_GetUnit(unit_type).GetFlags() & REGENERATING_UNIT)) {
            result[i] = demand.threats->GetShare(unit_type, unit_values, demand.kinds, percent);
        }
    }

    return result;
}

WeightTable DefenseManager::GetOrderTable(ResourceID unit_type, std::vector<DefenseDemand>& demands, int32_t percent,
                                          uint16_t team) const {
    UnitValues* const values = UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], unit_type);
    const bool is_aircraft_ordered = ResourceManager_GetUnit(unit_type).GetFlags() & MOBILE_AIR_UNIT;
    int32_t ordered_share;
    const DefenseDemand* const demand = DefenseManager_FindDemand(demands, unit_type, values, percent, ordered_share);
    std::vector<int32_t> shares(weight_table.GetCount(), 0);
    WeightTable result(weight_table);

    if (demand) {
        shares = GetShares(*demand, percent, team);
    }

    for (uint32_t i = 0; i < result.GetCount(); ++i) {
        const bool is_aircraft = ResourceManager_GetUnit(result[i].unit_type).GetFlags() & MOBILE_AIR_UNIT;

        if (shares[i] < ordered_share || (is_aircraft_ordered && !is_aircraft)) {
            shares[i] = 0;
        }

        result[i].weight = DefenseManager_GetWeight(result[i].weight, shares[i]);
    }

    return result;
}

void DefenseManager::MaintainDefences(Task* task) {
    SmartPointer<Task> maintenance_task;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).IsReadyForOrders(task)) {
            maintenance_task = nullptr;

            if ((*it).GetBaseValues()->GetAttribute(ATTRIB_HITS) != (*it).hits &&
                ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_APPRENTICE) {
                maintenance_task = new (std::nothrow) TaskRepair(it->Get());

            } else if ((*it).ammo < (*it).GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) * 2) {
                maintenance_task = new (std::nothrow) TaskReload(it->Get());
            }

            if (maintenance_task) {
                TaskManager.AppendTask(*maintenance_task);
            }
        }
    }
}

void DefenseManager::EvaluateNeeds(uint16_t team, int32_t* unit_counts) {
    for (const ResourceID unit_type : GetOrderedTypes()) {
        const ResourceID builder_type = AiPlayer_Teams[team].GetBuilderType(unit_type);

        if (builder_type != INVALID_ID) {
            if (unit_counts[builder_type] > 0) {
                --unit_counts[builder_type];
            }
        }
    }
}

/* The units on order fill the largest demands that they can help with, and each new unit the largest demand that is
 * left. The more a type takes on of the threats there, the more often it is drawn. A demand that no free factory builds
 * for waits.
 */
void DefenseManager::PlanDefenses(std::vector<DefenseDemand>& demands, int32_t percent, Task* task, Point site,
                                  int32_t* unit_counts) {
    const uint16_t team = task->GetTeam();
    TeamUnits* const team_units = UnitsManager_TeamInfo[team].team_units;
    SmartPointer<TaskObtainUnits> request;
    std::vector<ResourceID> builder_types;
    DefenseDemand* demand;

    for (uint32_t i = 0; i < weight_table.GetCount(); ++i) {
        builder_types.push_back(AiPlayer_Teams[team].GetBuilderType(weight_table[i].unit_type));
    }

    for (const ResourceID unit_type : GetOrderedTypes()) {
        int32_t share;

        demand =
            DefenseManager_FindDemand(demands, unit_type, team_units->GetCurrentUnitValues(unit_type), percent, share);

        if (demand) {
            demand->lack -= share;
        }
    }

    demand = DefenseManager_GetLargestDemand(demands);

    while (demand) {
        std::vector<int32_t> shares = GetShares(*demand, percent, team);
        WeightTable table(weight_table);

        for (uint32_t i = 0; i < table.GetCount(); ++i) {
            if (builder_types[i] == INVALID_ID || unit_counts[builder_types[i]] <= 0) {
                shares[i] = 0;
            }

            table[i].weight = DefenseManager_GetWeight(table[i].weight, shares[i]);
        }

        auto unit_type = table.RollUnitType();

        if (unit_type != INVALID_ID) {
            for (uint32_t i = 0; i < table.GetCount(); ++i) {
                if (table[i].unit_type == unit_type) {
                    demand->lack -= shares[i];

                    --unit_counts[builder_types[i]];
                }
            }

            if (!request) {
                request = new (std::nothrow) TaskObtainUnits(task, site);
            }

            request->AddUnit(unit_type);

        } else {
            demand->lack = 0;
        }

        demand = DefenseManager_GetLargestDemand(demands);
    }

    if (request) {
        requests.PushBack(*request);
        TaskManager.AppendTask(*request);
    }
}
