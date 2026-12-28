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

#include "production_manager.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "access.hpp"
#include "allocmenu.hpp"
#include "game_manager.hpp"
#include "message_manager.hpp"
#include "remote.hpp"
#include "task.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

class ProductionManager {
    uint16_t team;
    SmartPointer<Complex> complex;
    Cargo prev_net_production;
    Cargo inventory;
    Cargo net_production;
    Cargo total;
    Cargo production_capacity;
    uint16_t combined_production_capacity;
    uint16_t power_station_count;
    uint16_t power_generator_count;
    uint16_t power_station_active;
    uint16_t power_generator_active;
    SmartPointer<UnitInfo> selected_unit;
    SmartObjectArray<ResourceID> units;
    bool show_messages;
    std::vector<Message> lines;

    [[nodiscard]] bool IsMember(const UnitInfo* unit) const;
    void UpdateUnitPowerConsumption(UnitInfo* unit, uint16_t* generator_count, uint16_t* generator_active);
    void UpdatePowerConsumption(UnitInfo* unit);
    void ChangeProduction(const int32_t type, const int32_t amount);
    int32_t FreeUpProductionCapacity(const int32_t type, int32_t amount);
    int32_t SwapProduction(const int32_t type_to_increase, const int32_t type_to_reduce, int32_t amount);
    void ComposeIndustryMessage(UnitInfo* const unit, const bool is_turned_on, const char* material);
    bool PowerOn(ResourceID unit_type);
    void SatisfyPowerDemand(int32_t amount);
    void UpdateUnitLifeConsumption(UnitInfo* unit);
    bool ValidateAuxilaryIndustry(UnitInfo* const unit, const bool forceful_shutoff);
    bool IsIndustryStoppable(UnitInfo* const unit, const bool mode);
    bool ValidateIndustry(UnitInfo* const unit, const bool mode);

    friend bool ProductionManager_UpdateIndustryOrders(const uint16_t team, Complex* const complex);
    friend void ProductionManager_OptimizeProduction(const uint16_t team, Complex* const complex, UnitInfo* const unit,
                                                     bool show_messages);

public:
    ProductionManager(const uint16_t team, Complex* const complex);
    ~ProductionManager();

    void OptimizePowerProduction();
    void OptimizePowerConsumption();
    int32_t OptimizeCargoProduction(const int32_t type, int32_t amount, const bool mode);
    bool CheckPowerNeed(const int32_t amount);
    void UpdateLifeConsumption();
    bool OptimizeIndustry(const bool mode);
    bool OptimizeAuxilaryIndustry(const ResourceID unit_type, const bool forceful_shutoff);
    bool OptimizeMiningIndustry();
    void DrawResourceMessage();
};

ProductionManager::ProductionManager(const uint16_t team, Complex* const complex) {
    this->team = team;
    this->complex = complex;

    show_messages = false;

    power_generator_active = 0;
    power_generator_count = 0;
    power_station_active = 0;
    power_station_count = 0;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if (IsMember(it->Get())) {
            Cargo cargo;

            cargo = Cargo_GetInventory(it->Get());

            inventory += cargo;
            total += cargo;

            cargo = Cargo_GetNetProduction(it->Get(), true);

            total += cargo;

            if (cargo.raw > 0) {
                net_production.raw += cargo.raw;
            }

            if (cargo.fuel > 0) {
                net_production.fuel += cargo.fuel;
            }

            if (cargo.gold > 0) {
                net_production.gold += cargo.gold;
            }

            if (cargo.power > 0) {
                net_production.power += cargo.power;
            }

            if (cargo.life > 0) {
                net_production.life += cargo.life;
            }

            if ((*it).GetUnitType() == POWGEN && !(*it).IsDisabled()) {
                if ((*it).IsSwitchedOn()) {
                    ++power_generator_active;
                }

                ++power_generator_count;
            }

            if ((*it).GetUnitType() == POWERSTN && !(*it).IsDisabled()) {
                if ((*it).IsSwitchedOn()) {
                    ++power_station_active;
                }

                ++power_station_count;
            }

            if ((*it).GetUnitType() == MININGST && (*it).IsSwitchedOn()) {
                production_capacity.raw += std::min(static_cast<int32_t>((*it).raw_mining_max), 16);
                production_capacity.fuel += std::min(static_cast<int32_t>((*it).fuel_mining_max), 16);
                production_capacity.gold += std::min(static_cast<int32_t>((*it).gold_mining_max), 16);

                combined_production_capacity = std::min(
                    static_cast<int32_t>((*it).raw_mining_max + (*it).fuel_mining_max + (*it).gold_mining_max), 16);
            }
        }
    }

    prev_net_production = net_production;
}

ProductionManager::~ProductionManager() {}

/* Whether the building takes part in the complex's economy. A destroyed one stays in its complex until its explosion
 * removes it, but it produces and consumes nothing more and takes no orders.
 */
bool ProductionManager::IsMember(const UnitInfo* const unit) const {
    return complex == unit->GetComplex() && UnitsManager_IsLiving(unit);
}

void ProductionManager::UpdateUnitPowerConsumption(UnitInfo* unit, uint16_t* generator_count,
                                                   uint16_t* generator_active) {
    if (!unit->IsDisabled()) {
        if (unit->IsSwitchedOn()) {
            if (*generator_active > 0) {
                --*generator_active;

            } else {
                ComposeIndustryMessage(unit, false, "fuel");
                UnitsManager_SetNewOrder(unit, ORDER_REQUEST_ECONOMY, ORDER_POWER_OFF, ORDER_STATE_INIT);
            }

        } else {
            if (*generator_active == *generator_count) {
                ComposeIndustryMessage(unit, true, "power");
                UnitsManager_SetNewOrder(unit, ORDER_REQUEST_ECONOMY, ORDER_POWER_ON, ORDER_STATE_INIT);
                --*generator_active;
            }
        }

        --*generator_count;
    }
}

void ProductionManager::UpdatePowerConsumption(UnitInfo* unit) {
    if (IsMember(unit) && Cargo_GetPowerConsumptionRate(unit->GetUnitType()) < 0) {
        if (unit->GetUnitType() == POWGEN) {
            UpdateUnitPowerConsumption(unit, &power_generator_count, &power_generator_active);

        } else {
            UpdateUnitPowerConsumption(unit, &power_station_count, &power_station_active);
        }
    }
}

void ProductionManager::ChangeProduction(const int32_t type, const int32_t amount) {
    if (amount != 0) {
        switch (type) {
            case CARGO_MATERIALS: {
                net_production.raw += amount;
                total.raw += amount;
            } break;

            case CARGO_FUEL: {
                net_production.fuel += amount;
                total.fuel += amount;
            } break;

            case CARGO_GOLD: {
                net_production.gold += amount;
                total.gold += amount;
            } break;
        }
    }
}

int32_t ProductionManager::FreeUpProductionCapacity(const int32_t type, int32_t amount) {
    int32_t available = net_production.Get(type);
    int32_t result;

    if (amount > available) {
        amount = available;
    }

    available = total.Get(type);

    if (amount > available) {
        amount = available;
    }

    if (amount > 0) {
        AllocMenu_ReduceProduction(complex.Get(), type, amount);
        ChangeProduction(type, -amount);

        result = amount;

    } else {
        result = 0;
    }

    return result;
}

int32_t ProductionManager::SwapProduction(const int32_t type_to_increase, const int32_t type_to_reduce,
                                          int32_t amount) {
    int32_t result;

    if (type_to_increase != type_to_reduce && amount > 0) {
        switch (type_to_increase) {
            case CARGO_MATERIALS: {
                amount = std::min(amount, static_cast<int32_t>(production_capacity.raw - net_production.raw));
            } break;

            case CARGO_FUEL: {
                amount = std::min(amount, static_cast<int32_t>(production_capacity.fuel - net_production.fuel));
            } break;

            case CARGO_GOLD: {
                amount = std::min(amount, static_cast<int32_t>(production_capacity.gold - net_production.gold));
            } break;
        }

        switch (type_to_reduce) {
            case CARGO_MATERIALS: {
                amount = std::min(amount, static_cast<int32_t>(net_production.raw));
            } break;

            case CARGO_FUEL: {
                amount = std::min(amount, static_cast<int32_t>(net_production.fuel));
            } break;

            case CARGO_GOLD: {
                amount = std::min(amount, static_cast<int32_t>(net_production.gold));
            } break;
        }

        if (amount > 0) {
            amount = FreeUpProductionCapacity(type_to_reduce, amount);

            const int32_t supplied_amount =
                AllocMenu_Optimize(complex.Get(), type_to_increase, amount, type_to_increase);

            ChangeProduction(type_to_increase, supplied_amount);

            if (supplied_amount < amount) {
                AllocMenu_Optimize(complex.Get(), type_to_reduce, amount - supplied_amount, type_to_reduce);
                ChangeProduction(type_to_reduce, amount - supplied_amount);

                amount = supplied_amount;
            }

            result = amount;

        } else {
            result = 0;
        }

    } else {
        result = 0;
    }

    return result;
}

/* Adds a line about the first building of each type that goes on or off, and the noun of what it is for. About the
 * selected building the line tells why it cannot do what the player wants.
 */
void ProductionManager::ComposeIndustryMessage(UnitInfo* const unit, const bool is_turned_on, const char* material) {
    auto unit_type{unit->GetUnitType()};

    if (show_messages && units->Find(&unit_type) == -1) {
        const std::string& unit_id = ResourceManager_GetUnit(unit_type).GetId();

        units.PushBack(&unit_type);

        if (selected_unit == unit) {
            lines.push_back(
                Message(is_turned_on ? 0xcfb8 : 0xcdcc).AddNoun("unit", unit_id).AddNoun("material", material));

        } else {
            if (lines.empty()) {
                lines.push_back(Message(0x3226));
            }

            lines.push_back(
                Message(is_turned_on ? 0xd25b : 0xb9d9).AddNoun("material", material).AddNoun("unit", unit_id));
        }
    }
}

bool ProductionManager::PowerOn(ResourceID unit_type) {
    bool result;

    if (Cargo_GetFuelConsumptionRate(unit_type) > total.fuel) {
        if (units->Find(&unit_type) == -1) {
            units.PushBack(&unit_type);

            lines.push_back(Message(0xcdcc)
                                .AddNoun("unit", ResourceManager_GetUnit(unit_type).GetId())
                                .AddNoun("material", "fuel"));
        }

        result = true;

    } else {
        result = false;
    }

    return result;
}

void ProductionManager::SatisfyPowerDemand(int32_t amount) {
    OptimizePowerProduction();

    if (show_messages && total.power < amount) {
        if (power_generator_count <= power_generator_active || !PowerOn(POWGEN)) {
            if (power_station_count > power_station_active) {
                PowerOn(POWERSTN);
            }
        }
    }
}

void ProductionManager::UpdateUnitLifeConsumption(UnitInfo* unit) {
    if (IsMember(unit) && Cargo_GetLifeConsumptionRate(unit->GetUnitType()) < 0 && !unit->IsDisabled() &&
        !unit->IsSwitchedOn() && unit->GetOrderState() != ORDER_STATE_INIT &&
        CheckPowerNeed(Cargo_GetPowerConsumptionRate(unit->GetUnitType()))) {
        int32_t life_consumption_rate = Cargo_GetLifeConsumptionRate(unit->GetUnitType());

        total.life -= life_consumption_rate;
        net_production.life -= life_consumption_rate;

        ComposeIndustryMessage(unit, true, "workers");

        UnitsManager_SetNewOrder(unit, ORDER_REQUEST_ECONOMY, ORDER_POWER_ON, ORDER_STATE_INIT);
    }
}

bool ProductionManager::ValidateAuxilaryIndustry(UnitInfo* const unit, const bool forceful_shutoff) {
    bool result;

    if (IsMember(unit) && !unit->IsSwitchedOff() && !unit->IsDisabled() && unit->GetOrder() != ORDER_IDLE) {
        Cargo production;

        production = Cargo_GetNetProduction(unit, true);

        if (production.raw < 0 || production.fuel < 0 || production.gold < 0 || production.power < 0 ||
            production.life < 0) {
            if (forceful_shutoff || (production.raw < 0 && total.raw < 0) || (production.fuel < 0 && total.fuel < 0) ||
                (production.gold < 0 && total.gold < 0)) {
                bool power_needed = false;
                const char* material;

                if (production.raw < 0 && total.raw < 0) {
                    material = "raw_material";

                } else if (production.fuel < 0 && total.fuel < 0) {
                    material = "fuel";

                } else if (production.gold < 0 && total.gold < 0) {
                    material = "gold";

                } else if (production.power < 0 && (total.power < 0 || total.fuel < 0)) {
                    material = "power";
                    power_needed = true;

                } else if (production.life < 0 && total.life < 0) {
                    material = "workers";

                } else if (production.raw < 0) {
                    material = "raw_material";

                } else if (production.fuel < 0) {
                    material = "fuel";

                } else if (production.gold < 0) {
                    material = "gold";

                } else if (production.power < 0) {
                    material = "power";
                    power_needed = true;

                } else {
                    material = "workers";
                }

                ComposeIndustryMessage(unit, false, material);

                total -= production;

                if (power_needed) {
                    SatisfyPowerDemand(-production.power);
                }

                UnitsManager_SetNewOrder(unit, ORDER_REQUEST_ECONOMY, ORDER_POWER_OFF, ORDER_STATE_INIT);

                result = true;

            } else {
                result = false;
            }

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void ProductionManager::OptimizePowerProduction() {
    const int32_t power_generator_fuel_consumption_rate = Cargo_GetFuelConsumptionRate(POWGEN);
    const int32_t power_generator_power_consumption_rate = -Cargo_GetPowerConsumptionRate(POWGEN);
    const int32_t power_station_fuel_consumption_rate = Cargo_GetFuelConsumptionRate(POWERSTN);
    const int32_t power_station_power_consumption_rate = -Cargo_GetPowerConsumptionRate(POWERSTN);

    total.fuel += power_generator_fuel_consumption_rate * power_generator_active +
                  power_station_fuel_consumption_rate * power_station_active;

    total.power -= net_production.power;

    int32_t power = -total.power;

    int32_t count = (power_generator_power_consumption_rate * power_station_fuel_consumption_rate) /
                    power_generator_fuel_consumption_rate;

    power_station_active =
        (power + power_station_power_consumption_rate - count) / power_station_power_consumption_rate;

    if (power_station_active > power_station_count) {
        power_station_active = power_station_count;
    }

    power -= power_station_active * power_station_power_consumption_rate;

    if (power < 0) {
        power = 0;
    }

    power_generator_active =
        (power + power_generator_power_consumption_rate - 1) / power_generator_power_consumption_rate;

    if (power_generator_active > power_generator_count) {
        power_generator_active = power_generator_count;
    }

    power -= power_generator_active * power_generator_power_consumption_rate;

    if (power > 0) {
        int32_t count2 = (power + power_station_power_consumption_rate - 1) / power_station_power_consumption_rate;

        if (count2 > power_station_count - power_station_active) {
            count2 = power_station_count - power_station_active;
        }

        power_station_active += count2;

        power = -total.power - power_station_active * power_station_power_consumption_rate;

        if (power < 0) {
            power = 0;
        }

        power_generator_active =
            (power + power_generator_power_consumption_rate - 1) / power_generator_power_consumption_rate;

        if (power_generator_active > power_generator_count) {
            power_generator_active = power_generator_count;
        }
    }

    net_production.power = power_station_active * power_station_power_consumption_rate +
                           power_generator_active * power_generator_power_consumption_rate;

    total.power += net_production.power;

    total.fuel -= power_station_active * power_station_fuel_consumption_rate +
                  power_generator_active * power_generator_fuel_consumption_rate;
}

void ProductionManager::OptimizePowerConsumption() {
    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if (selected_unit != it->Get()) {
            UpdatePowerConsumption(it->Get());
        }
    }

    if (selected_unit) {
        UpdatePowerConsumption(selected_unit.Get());
    }
}

int32_t ProductionManager::OptimizeCargoProduction(const int32_t type, int32_t amount, const bool mode) {
    int32_t result;

    if (amount > 0) {
        int32_t free_capacity{0};
        int32_t reduced_gold_mining{0};
        int32_t reduced_raw_mining{0};
        int32_t reduced_fuel_mining{0};

        switch (type) {
            case CARGO_MATERIALS: {
                free_capacity = production_capacity.raw - net_production.raw;
            } break;

            case CARGO_FUEL: {
                free_capacity = production_capacity.fuel - net_production.fuel;
            } break;

            case CARGO_GOLD: {
                free_capacity = production_capacity.gold - net_production.gold;
            } break;

            default: {
                SDL_assert(0);
            } break;
        }

        if (free_capacity > 0 &&
            combined_production_capacity < (net_production.raw + net_production.fuel + net_production.gold)) {
            free_capacity = AllocMenu_Optimize(complex.Get(), type, amount, type);

        } else {
            free_capacity = 0;
        }

        ChangeProduction(type, free_capacity);

        amount -= free_capacity;

        reduced_gold_mining = SwapProduction(type, CARGO_GOLD, amount);

        amount -= reduced_gold_mining;

        reduced_raw_mining = SwapProduction(type, CARGO_MATERIALS, amount);

        amount -= reduced_raw_mining;

        reduced_fuel_mining = SwapProduction(type, CARGO_FUEL, amount);

        amount -= reduced_fuel_mining;

        free_capacity += reduced_raw_mining + reduced_fuel_mining + reduced_gold_mining;

        if (free_capacity == 0 || (amount != 0 && !mode)) {
            AllocMenu_ReduceProduction(complex.Get(), type, free_capacity);
            ChangeProduction(type, -free_capacity);

            AllocMenu_Optimize(complex.Get(), CARGO_GOLD, reduced_gold_mining, CARGO_GOLD);
            AllocMenu_Optimize(complex.Get(), CARGO_MATERIALS, reduced_raw_mining, CARGO_MATERIALS);
            AllocMenu_Optimize(complex.Get(), CARGO_FUEL, reduced_fuel_mining, CARGO_FUEL);

            ChangeProduction(CARGO_GOLD, reduced_gold_mining);
            ChangeProduction(CARGO_MATERIALS, reduced_raw_mining);
            ChangeProduction(CARGO_FUEL, reduced_fuel_mining);

            result = 0;

        } else {
            result = free_capacity;
        }

    } else {
        result = 1;
    }

    return result;
}

bool ProductionManager::CheckPowerNeed(const int32_t amount) {
    bool result;
    total.power -= amount;

    OptimizePowerProduction();

    if (total.fuel < 0) {
        OptimizeCargoProduction(CARGO_FUEL, -total.fuel, false);
    }

    if (total.fuel >= 0 && total.power >= 0) {
        result = true;

    } else {
        total.power += amount;

        OptimizePowerProduction();

        result = false;
    }

    return result;
}

void ProductionManager::UpdateLifeConsumption() {
    if (selected_unit) {
        UpdateUnitLifeConsumption(selected_unit.Get());
    }

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
         it != it_end && total.life < 0; ++it) {
        UpdateUnitLifeConsumption(it->Get());
    }
}

/* The rank of the unit's build among its team's orders, the least urgent highest. Builds that no order of a computer
 * holds rank last, in the order of the list.
 */
static uint64_t ProductionManager_GetBuildRank(UnitInfo* const unit) {
    Task* const task = unit->GetTask();
    uint64_t result = UINT64_MAX;

    if (task) {
        result = (static_cast<uint64_t>(task->GetPriority()) << 32) | task->GetId();
    }

    return result;
}

static bool ProductionManager_IsMoreUrgent(const SmartPointer<UnitInfo>& unit, const SmartPointer<UnitInfo>& other) {
    return ProductionManager_GetBuildRank(unit.Get()) < ProductionManager_GetBuildRank(other.Get());
}

bool ProductionManager::IsIndustryStoppable(UnitInfo* const unit, const bool mode) {
    return IsMember(unit) && unit->GetOrder() == ORDER_BUILD && unit->GetOrderState() != ORDER_STATE_BUILD_CANCEL &&
           unit->GetOrderState() != ORDER_STATE_BUILD_ABORT && unit->GetOrderState() != ORDER_STATE_UNIT_READY &&
           Cargo_GetRawConsumptionRate(unit->GetUnitType(), 1) > 0 && (mode || total.raw < 0);
}

bool ProductionManager::ValidateIndustry(UnitInfo* const unit, const bool mode) {
    bool result;

    if (IsIndustryStoppable(unit, mode)) {
        Cargo cargo = Cargo_GetNetProduction(unit, true);

        if (cargo.life < 0 && total.life < 0) {
            ComposeIndustryMessage(unit, false, "workers");

        } else if (mode) {
            ComposeIndustryMessage(unit, false, "power");

        } else {
            ComposeIndustryMessage(unit, false, "raw_material");
        }

        total -= cargo;

        if (mode) {
            SatisfyPowerDemand(Cargo_GetPowerConsumptionRate(unit->GetUnitType()));
        }

        UnitsManager_SetNewOrder(unit, ORDER_REQUEST_ECONOMY, ORDER_BUILD, ORDER_STATE_BUILD_ABORT);

        result = true;

    } else {
        result = false;
    }

    return result;
}

/* Stops the least urgent build, the selected unit's first among equals.
 */
bool ProductionManager::OptimizeIndustry(const bool mode) {
    UnitInfo* build = nullptr;
    uint64_t build_rank = 0;

    if (selected_unit && IsIndustryStoppable(selected_unit.Get(), mode)) {
        build = selected_unit.Get();
        build_rank = ProductionManager_GetBuildRank(build);
    }

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if (IsIndustryStoppable(it->Get(), mode)) {
            const uint64_t rank = ProductionManager_GetBuildRank(it->Get());

            if (!build || rank > build_rank) {
                build = it->Get();
                build_rank = rank;
            }
        }
    }

    return build && ValidateIndustry(build, mode);
}

bool ProductionManager::OptimizeMiningIndustry() {
    SmartPointer<UnitInfo> mine;
    Cargo minimum_demand;
    bool result;

    if (selected_unit && IsMember(selected_unit.Get()) && !selected_unit->IsSwitchedOff() &&
        !selected_unit->IsDisabled() && selected_unit->GetOrder() != ORDER_IDLE &&
        selected_unit->GetUnitType() == MININGST) {
        mine = selected_unit;

        minimum_demand = Cargo_GetNetProduction(selected_unit.Get(), true);

    } else {
        for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
             ++it) {
            if (IsMember(it->Get()) && !(*it).IsSwitchedOff() && !(*it).IsDisabled() &&
                (*it).GetOrder() != ORDER_IDLE && (*it).GetUnitType() == MININGST) {
                Cargo demand = Cargo_GetNetProduction(it->Get(), true);

                if (!mine || demand.fuel < minimum_demand.fuel) {
                    mine = it->Get();
                    minimum_demand = demand;
                }
            }
        }
    }

    if (mine) {
        net_production.raw -= mine->raw_mining;
        net_production.fuel -= mine->fuel_mining;
        net_production.gold -= mine->gold_mining;

        total -= minimum_demand;

        UnitsManager_SetNewOrder(mine.Get(), ORDER_REQUEST_ECONOMY, ORDER_POWER_OFF, ORDER_STATE_INIT);

        ComposeIndustryMessage(mine.Get(), false, "power");

        result = true;

    } else {
        result = false;
    }

    return result;
}

bool ProductionManager::OptimizeAuxilaryIndustry(const ResourceID unit_type, const bool forceful_shutoff) {
    if (selected_unit && selected_unit->GetUnitType() == unit_type &&
        ValidateAuxilaryIndustry(selected_unit.Get(), forceful_shutoff)) {
        return true;
    }

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetUnitType() == unit_type && ValidateAuxilaryIndustry(it->Get(), forceful_shutoff)) {
            return true;
        }
    }

    return false;
}

void ProductionManager::DrawResourceMessage() {
    if (lines.empty()) {
        lines.push_back(Message(0x3226));
    }

    if (net_production.raw != prev_net_production.raw) {
        lines.push_back(Message(net_production.raw > prev_net_production.raw ? 0x61fa : 0x3d58)
                            .AddInteger("amount", net_production.raw));
    }

    if (net_production.fuel != prev_net_production.fuel) {
        lines.push_back(Message(net_production.fuel > prev_net_production.fuel ? 0x1dfe : 0xf957)
                            .AddInteger("amount", net_production.fuel));
    }

    if (net_production.gold != prev_net_production.gold) {
        lines.push_back(Message(net_production.gold > prev_net_production.gold ? 0x17c7 : 0x1226)
                            .AddInteger("amount", net_production.gold));
    }

    MessageManager_DrawMessage(Message(lines), MESSAGE_BOX_NOTICE, MESSAGE_BOX_MODELESS, false, true);
}

/* Restarts the starved builds of the complex that the materials allow, the most urgent first.
 */
bool ProductionManager_UpdateIndustryOrders(const uint16_t team, Complex* const complex) {
    ProductionManager manager(team, complex);
    std::vector<SmartPointer<UnitInfo>> builds;
    bool is_found = false;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if (manager.IsMember(it->Get()) && (*it).IsBuildStarved() && !(*it).IsDisabled() && (*it).storage == 0) {
            builds.push_back(*it);
        }
    }

    std::stable_sort(builds.begin(), builds.end(), ProductionManager_IsMoreUrgent);

    for (size_t i = 0; i < builds.size() && manager.total.raw > 0; ++i) {
        UnitInfo* const unit = builds[i].Get();

        if (Cargo_GetRawConsumptionRate(unit->GetUnitType(), unit->GetMaxAllowedBuildRate()) <= manager.total.raw &&
            Cargo_GetLifeConsumptionRate(unit->GetUnitType()) <= manager.total.life &&
            manager.CheckPowerNeed(Cargo_GetPowerConsumptionRate(unit->GetUnitType()))) {
            manager.total.raw -= Cargo_GetRawConsumptionRate(unit->GetUnitType(), unit->GetMaxAllowedBuildRate());
            manager.total.life -= Cargo_GetLifeConsumptionRate(unit->GetUnitType());

            unit->BuildOrder(ORDER_REQUEST_ECONOMY, {});

            is_found = true;
        }
    }

    manager.OptimizePowerConsumption();

    return is_found;
}

void ProductionManager_OptimizeProduction(const uint16_t team, Complex* const complex, UnitInfo* const unit,
                                          bool show_messages) {
    if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_REMOTE) {
        Access_UpdateResourcesTotal(complex);

        ProductionManager manager(team, complex);

        if (manager.total.raw >= 0 && manager.total.fuel >= 0 && manager.total.gold >= 0 && manager.total.power >= 0 &&
            manager.total.life >= 0) {
            show_messages = false;
        }

        manager.selected_unit = unit;
        manager.show_messages = show_messages;

        manager.OptimizePowerProduction();

        while (manager.total.raw < 0 || manager.total.fuel < 0 || manager.total.power < 0 || manager.total.life < 0 ||
               manager.total.gold < 0) {
            manager.CheckPowerNeed(0);

            if (manager.total.raw < 0) {
                manager.OptimizeCargoProduction(CARGO_MATERIALS, -manager.total.raw, false);
            }

            if (manager.total.fuel < 0) {
                manager.OptimizeCargoProduction(CARGO_FUEL, -manager.total.fuel, false);
            }

            if (manager.total.gold < 0) {
                manager.OptimizeCargoProduction(CARGO_GOLD, -manager.total.gold, false);
            }

            bool flag = false;

            if ((manager.total.raw < 0 || manager.total.fuel < 0 || manager.total.gold < 0) &&
                (manager.OptimizeIndustry(false) || manager.OptimizeAuxilaryIndustry(COMMTWR, false))) {
                flag = true;
            }

            if (!flag) {
                if (manager.total.life < 0) {
                    manager.UpdateLifeConsumption();
                }

                if (manager.total.raw < 0 || manager.total.fuel < 0 || manager.total.power < 0 ||
                    manager.total.life < 0 || manager.total.gold < 0) {
                    if ((!manager.selected_unit || !manager.ValidateIndustry(manager.selected_unit.Get(), true)) &&
                        !manager.OptimizeAuxilaryIndustry(RESEARCH, true) &&
                        !manager.OptimizeAuxilaryIndustry(GREENHSE, true) &&
                        !manager.OptimizeAuxilaryIndustry(COMMTWR, true) && !manager.OptimizeIndustry(true) &&
                        !manager.OptimizeMiningIndustry()) {
                        break;
                    }
                }
            }
        }

        manager.OptimizePowerProduction();
        manager.OptimizePowerConsumption();

        Access_UpdateResourcesTotal(complex);

        if (Remote_IsNetworkGame && GameManager_PlayerTeam == team) {
            Remote_SendNetPacket_11(team, complex);
        }

        if (show_messages) {
            manager.DrawResourceMessage();
        }
    }
}
