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

#include "aiattack.hpp"

#include <algorithm>
#include <vector>

#include "access.hpp"
#include "ai.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "randomizer.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "task_manager.hpp"
#include "taskattack.hpp"
#include "taskfrontalattack.hpp"
#include "taskmove.hpp"
#include "taskstealthoperation.hpp"
#include "tasktransport.hpp"
#include "taskwaittoattack.hpp"
#include "transportermap.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "zonewalker.hpp"

/* The least chance at which an infiltrator without experience disables a target, the step for each point of
 * experience, and the highest chance there is.
 */
static constexpr int32_t AiAttack_MinimumStealthChance{75};
static constexpr int32_t AiAttack_StealthChanceStep{5};
static constexpr int32_t AiAttack_HighestStealthChance{90};

int32_t AiAttack_GetTargetValue(UnitInfo* unit) {
    int32_t result;

    int32_t attack_range = unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE);
    int32_t turns_to_build = Ai_GetDefinitionTurns(unit->GetUnitType());

    if (turns_to_build > 4) {
        if (attack_range >= 10 || unit->GetUnitType() == COMMANDO || unit->GetUnitType() == SUBMARNE ||
            turns_to_build < 8) {
            result = attack_range;

        } else {
            result = 10;
        }

    } else {
        result = unit->GetBaseValues()->GetAttribute(ATTRIB_SCAN);
    }

    return result;
}

bool AiAttack_DecideDesperationAttack(UnitInfo* attacker, const SpottedUnit& target) {
    bool result;

    if (target.GetAmmo() > 0) {
        if (Task_IsUnitDoomedToDestruction(attacker, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE)) {
            result = true;

        } else {
            const ResourceID enemy_type = target.GetUnitType();
            UnitValues* const enemy_values = target.GetValues();
            const int32_t reach = enemy_values->GetAttribute(ATTRIB_RANGE) + enemy_values->GetAttribute(ATTRIB_SPEED);
            SmartList<UnitInfo>::Iterator it;

            for (it = UnitsManager_StationaryUnits.Begin(); it != UnitsManager_StationaryUnits.End(); ++it) {
                if ((*it).team == attacker->team && (*it).IsVisibleToTeam(target.GetUnitTeam()) &&
                    (*it).GetBaseValues()->GetAttribute(ATTRIB_TURNS) >
                        attacker->GetBaseValues()->GetAttribute(ATTRIB_TURNS) &&
                    Access_IsValidAttackTarget(enemy_type, target.GetUnitFlags(), (*it).GetUnitType(), (*it).flags,
                                               Point((*it).grid_x, (*it).grid_y)) &&
                    Access_IsWithinAttackRange(enemy_type, target.GetLastPosition(), (*it).grid_x, (*it).grid_y,
                                               reach)) {
                    break;
                }
            }

            if (it != UnitsManager_StationaryUnits.End()) {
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

bool AiAttack_ChooseSiteToSabotage(UnitInfo* unit1, const SpottedUnit& target, Point* site, int32_t* projected_damage,
                                   int32_t caution_level) {
    auto info_map = AiPlayer_Teams[unit1->team].GetInfoMap();
    const Point target_position = target.GetLastPosition();
    Point position;
    bool result = false;
    int16_t** damage_potential_map = AiPlayer_Teams[unit1->team].GetDamagePotentialMap(unit1, caution_level);
    int32_t distance;
    int32_t minimum_distance = INT16_MAX;
    int32_t damage_potential = 0;
    int32_t range;
    bool is_seen = true;

    *projected_damage = INT16_MAX;

    if (Task_IsAdjacent(target, unit1->grid_x, unit1->grid_y)) {
        site->x = unit1->grid_x;
        site->y = unit1->grid_y;

        minimum_distance = 0;

        if (damage_potential_map) {
            damage_potential = damage_potential_map[site->x][site->y];
        }

        *projected_damage = damage_potential;
        is_seen = AiPlayer_Teams[unit1->team].IsInEnemySight(unit1, *site);

        result = true;
    }

    if (target.GetUnitFlags() & BUILDING) {
        range = 3;

    } else {
        range = 2;
    }

    position.x = target_position.x - 1;
    position.y = target_position.y - 1 + range;

    for (int32_t direction = 0; direction < 8; direction += 2) {
        for (int32_t i = 0; i < range; ++i) {
            position += DIRECTION_OFFSETS[direction];

            if (position.x >= 0 && position.x < ResourceManager_MapSize.x && position.y >= 0 &&
                position.y < ResourceManager_MapSize.y) {
                if (damage_potential_map) {
                    damage_potential = damage_potential_map[position.x][position.y];
                }

                /* the least damage first, then a site the enemy does not detect, then the nearest
                 */
                if (damage_potential <= *projected_damage) {
                    const bool is_site_seen = AiPlayer_Teams[unit1->team].IsInEnemySight(unit1, position);

                    distance = Access_GetApproximateDistance(position.x - unit1->grid_x, position.y - unit1->grid_y);

                    if (damage_potential < *projected_damage || (is_seen && !is_site_seen) ||
                        (is_site_seen == is_seen && distance < minimum_distance)) {
                        if (!info_map || !(info_map[position.x][position.y] & INFO_MAP_CLEAR_OUT_ZONE)) {
                            if (Access_IsAccessible(unit1->GetUnitType(), unit1->team, position.x, position.y,
                                                    AccessModifier_SameClassBlocks)) {
                                *projected_damage = damage_potential;
                                *site = position;
                                minimum_distance = distance;
                                is_seen = is_site_seen;

                                result = true;
                            }
                        }
                    }
                }
            }
        }
    }

    return result;
}

bool AiAttack_ChooseSiteForAttacker(UnitInfo* unit, Point target, Point* site, int32_t* projected_damage,
                                    int32_t caution_level, int32_t range, bool mode) {
    ZoneWalker walker(target, range);
    auto info_map = AiPlayer_Teams[unit->team].GetInfoMap();
    int16_t** damage_potential_map;
    bool result = false;
    int32_t distance1 = range;
    int32_t distance2;
    int32_t distance3;
    int32_t damage;
    TransporterMap transporter_map(unit, 0x02, CAUTION_LEVEL_NONE);
    bool is_better;
    bool is_seen = true;

    if (mode) {
        distance1 = unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE) + unit->speed;
        if ((ResourceManager_GetUnit(unit->GetUnitType()).GetLandType() & (SURFACE_TYPE_LAND | SURFACE_TYPE_WATER)) ==
                (SURFACE_TYPE_LAND | SURFACE_TYPE_WATER) &&
            !(unit->flags & MOBILE_AIR_UNIT)) {
            mode = false;
        }
    }

    distance1 = distance1 * distance1;

    damage_potential_map = AiPlayer_Teams[unit->team].GetDamagePotentialMap(unit, caution_level);

    *projected_damage = INT16_MAX;

    distance2 = Access_GetSquaredDistance(unit, target);
    distance3 = Access_GetSquaredDistance(unit, target);

    damage = 0;

    if (distance3 <= range * range && distance3 <= distance1) {
        site->x = unit->grid_x;
        site->y = unit->grid_y;
        distance2 = 0;

        if (damage_potential_map) {
            damage = damage_potential_map[site->x][site->y];
        }

        *projected_damage = damage;
        is_seen = AiPlayer_Teams[unit->team].IsInEnemySight(unit, *site);

        result = true;
    }

    /* the least damage first, then a site the enemy does not see, then the nearest
     */
    do {
        if (damage_potential_map) {
            damage = damage_potential_map[walker.GetGridX()][walker.GetGridY()];

            if (damage <= *projected_damage || distance2 > distance1) {
                const bool is_site_seen =
                    AiPlayer_Teams[unit->team].IsInEnemySight(unit, *walker.GetCurrentLocation());

                distance3 = Access_GetSquaredDistance(unit, *walker.GetCurrentLocation());

                if (damage > *projected_damage) {
                    is_better = distance3 <= distance1;

                } else {
                    is_better = damage < *projected_damage || (is_seen && !is_site_seen) ||
                                (is_site_seen == is_seen && distance3 < distance2);
                }

                if (is_better) {
                    is_better = false;

                    if (!info_map || !(info_map[walker.GetGridX()][walker.GetGridY()] & INFO_MAP_CLEAR_OUT_ZONE)) {
                        if (Access_IsAccessible(unit->GetUnitType(), unit->team, walker.GetGridX(), walker.GetGridY(),
                                                AccessModifier_SameClassBlocks)) {
                            is_better = !mode || transporter_map.Search(*walker.GetCurrentLocation());
                        }
                    }

                    if (is_better) {
                        *projected_damage = damage;
                        is_seen = is_site_seen;

                        result = true;

                        distance2 = distance3;
                        *site = *walker.GetCurrentLocation();
                    }
                }
            }
        }

    } while (walker.FindNext());

    return result;
}

int32_t AiAttack_GetReach(UnitInfo* unit) { return AiAttack_GetReach(unit->GetBaseValues()); }

int32_t AiAttack_GetReach(UnitValues* values) {
    int32_t result = values->GetAttribute(ATTRIB_RANGE);

    if (values->GetAttribute(ATTRIB_MOVE_AND_FIRE)) {
        result += values->GetAttribute(ATTRIB_SPEED);
    }

    if (values->GetAttribute(ATTRIB_SCAN) > result) {
        result = values->GetAttribute(ATTRIB_SCAN);
    }

    return result;
}

// the target reaches a stationary unit of team from where the team saw it last; an alien unit never does
bool AiAttack_IsWithinReach(const SpottedUnit& target, uint16_t team) {
    bool result;
    int32_t distance;
    Point line_distance;

    if (target.GetUnitTeam() == PLAYER_TEAM_ALIEN) {
        result = false;

    } else {
        const Point position = target.GetLastPosition();

        distance = AiAttack_GetReach(target.GetValues());
        distance = distance * distance;

        if (distance) {
            for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                 it != it_end; ++it) {
                if ((*it).team == team) {
                    line_distance.x = position.x - (*it).grid_x;
                    line_distance.y = position.y - (*it).grid_y;

                    if (line_distance.x * line_distance.x + line_distance.y * line_distance.y <= distance) {
                        return true;
                    }
                }
            }

            result = false;

        } else {
            result = false;
        }
    }

    return result;
}

bool AiAttack_IsTurretUrgent(ResourceID turret_type, uint16_t team, Point site) {
    const int32_t range =
        UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], turret_type)->GetAttribute(ATTRIB_RANGE);
    SmartList<SpottedUnit>& records = AiPlayer_Teams[team].GetSpottedUnits();
    std::vector<UnitInfo*> buildings;
    bool result = false;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == team && Access_GetSquaredDistance(it->Get(), site) <= range * range) {
            buildings.push_back(it->Get());
        }
    }

    for (auto it = records.Begin(), it_end = records.End(); it != it_end && !result; ++it) {
        if ((*it).GetUnitTeam() != PLAYER_TEAM_ALIEN &&
            Access_IsValidAttackTargetType(turret_type, (*it).GetUnitType())) {
            const Point position = (*it).GetLastPosition();
            const int32_t reach = AiAttack_GetReach((*it).GetValues());

            for (size_t i = 0; i < buildings.size() && !result; ++i) {
                result = Access_GetSquaredDistance(buildings[i], position) <= reach * reach;
            }
        }
    }

    return result;
}

/* Whether a unit of the type and team finds the unit: a unit that is not stealthy, one that the team has found, and one
 * whose stealth the type detects.
 */
static bool AiAttack_IsFoundBy(UnitInfo& unit, ResourceID unit_type, uint16_t team) {
    return !unit.IsStealthy() || unit.IsDetectedByTeam(team) ||
           (Access_IsStealthSeaDetector(unit_type) && UnitsManager_IsUnitUnderWater(&unit)) ||
           (Access_IsStealthLandDetector(unit_type) && unit.GetUnitType() == COMMANDO);
}

int32_t AiAttack_GetDanger(const SpottedUnit& target, uint16_t team) {
    SmartList<UnitInfo>* const lists[] = {&UnitsManager_MobileLandSeaUnits, &UnitsManager_MobileAirUnits,
                                          &UnitsManager_StationaryUnits};
    UnitValues* const values = target.GetValues();
    const ResourceID target_type = target.GetUnitType();
    const uint16_t target_team = target.GetUnitTeam();
    int32_t result = 0;

    if (target_team != PLAYER_TEAM_ALIEN && values->GetAttribute(ATTRIB_ATTACK) > 0) {
        const uint32_t flags = target.GetUnitFlags();
        const uint32_t attack_flags = (flags & MOBILE_AIR_UNIT) ? (flags | HOVERING) : flags;
        const int32_t reach = values->GetAttribute(ATTRIB_SPEED) + values->GetAttribute(ATTRIB_RANGE);
        const int32_t rounds = values->GetAttribute(ATTRIB_ROUNDS);
        const Point position = target.GetLastPosition();

        for (auto units : lists) {
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                UnitInfo& unit = *it;

                if (unit.team == team && unit.hits > 0 && unit.GetOrder() != ORDER_IDLE &&
                    Access_GetSquaredDistance(&unit, position) <= reach * reach &&
                    Access_IsValidAttackTarget(target_type, attack_flags, unit.GetUnitType(), unit.flags,
                                               Point(unit.grid_x, unit.grid_y)) &&
                    AiAttack_IsFoundBy(unit, target_type, target_team)) {
                    const int32_t damage =
                        UnitsManager_GetAttackDamage(target_type, values, unit.GetUnitType(), unit.GetBaseValues(), 0);

                    result += std::min(rounds * damage, static_cast<int32_t>(unit.hits));
                }
            }
        }
    }

    return result;
}

bool AiAttack_IsValidSabotageTarget(UnitInfo* unit, const SpottedUnit& target) {
    const uint32_t target_flags = target.GetUnitFlags();
    bool result;

    // as for a player, an infiltrator sabotages only what it could target, which leaves submarines out
    if (unit->GetUnitType() != COMMANDO || !(target_flags & ELECTRONIC_UNIT) || (target_flags & HOVERING) ||
        !AiAttack_IsValidAttackTarget(unit, target)) {
        result = false;

    } else if (!target.IsDisabled()) {
        result = true;

    } else {
        // only a steal is left against a disabled unit, and what the unit holds shows while the team sees it
        result = target.IsVisible() ? target.GetVisibleUnit()->IsStealable() : !(target_flags & STATIONARY);
    }

    return result;
}

// the attacker is ordered to attack the target, which it can only while its team sees the target and the target is
// within its range
bool AiAttack_ProcessAttack(UnitInfo* attacker, const SpottedUnit& spotted_unit) {
    bool result;

    if (GameManager_IsActiveTurn(attacker->team) && spotted_unit.IsVisible()) {
        UnitInfo* const target = spotted_unit.GetVisibleUnit();

        if (attacker->delayed_reaction || Ai_GetReactionState() == AI_REACTION_STATE_ANIMATIONS_ACTIVE) {
            SmartPointer<Task> wait_to_attack_task(new (std::nothrow) TaskWaitToAttack(attacker));

            TaskManager.AppendTask(*wait_to_attack_task);

            result = true;

        } else {
            int32_t attack_range = attacker->GetBaseValues()->GetAttribute(ATTRIB_RANGE);
            bool is_valid;

            if (AiAttack_IsValidSabotageTarget(attacker, spotted_unit)) {
                attack_range = 1;
                is_valid = Task_IsAdjacent(target, attacker->grid_x, attacker->grid_y);

            } else {
                is_valid = UnitsManager_IsWithinAttackRange(attacker, target);
            }

            if (!is_valid) {
                return false;
            }

            const Point target_cell(target->grid_x, target->grid_y);

            if (attacker->shots > 0 || attacker->GetUnitType() != COMMANDO) {
                if (attacker->GetUnitType() == COMMANDO && attack_range == 1) {
                    UnitOrderType order;

                    if (target->IsDisabled()) {
                        order = ORDER_AWAIT_STEAL_UNIT;

                    } else {
                        order = ORDER_AWAIT_DISABLE_UNIT;
                    }

                    // the action resolves by the same rule, an action it refuses would only be repeated
                    if (order == ORDER_AWAIT_STEAL_UNIT &&
                        !UnitsManager_IsValidStealthTarget(attacker, target, ORDER_AWAIT_STEAL_UNIT)) {
                        order = ORDER_AWAIT_DISABLE_UNIT;
                    }

                    if (UnitsManager_IsValidStealthTarget(attacker, target, order)) {
                        Ai_SetReactionState(AI_REACTION_STATE_ANIMATIONS_ACTIVE);

                        attacker->stealth_dice_roll = Randomizer_Generate(101);

                        UnitsManager_SetNewOrder(attacker, ORDER_REQUEST_COMMAND, order, ORDER_STATE_INIT,
                                                 {.parent = target, .move_to = target_cell});

                        result = true;

                    } else {
                        result = false;
                    }

                } else {
                    if (attacker->shots > 0) {
                        Ai_SetReactionState(AI_REACTION_STATE_ANIMATIONS_ACTIVE);
                    }

                    UnitsManager_SetNewOrder(attacker, ORDER_REQUEST_COMMAND, ORDER_MOVE_TO_ATTACK,
                                             ORDER_STATE_EXECUTING_ORDER, {.enemy = target, .move_to = target_cell});

                    result = true;
                }

            } else {
                result = false;
            }
        }

    } else {
        result = false;
    }

    return result;
}

int32_t AiAttack_GetStealthChance(UnitInfo* attacker, const SpottedUnit& target, int32_t order) {
    int32_t result;

    if (target.IsVisible()) {
        result = UnitsManager_GetStealthChancePercentage(attacker, target.GetVisibleUnit(), order);

    } else {
        result = UnitsManager_GetStealthChancePercentage(attacker, target.GetValues(), order);
    }

    return result;
}

int32_t AiAttack_GetMinimumStealthChance(UnitInfo* infiltrator) {
    return std::min(AiAttack_MinimumStealthChance + infiltrator->GetExperience() * AiAttack_StealthChanceStep,
                    AiAttack_HighestStealthChance);
}

bool AiAttack_IsStealthActionWorthy(UnitInfo* infiltrator, const SpottedUnit& target) {
    bool result;

    if (!AiAttack_IsValidSabotageTarget(infiltrator, target)) {
        result = false;

    } else if (target.IsDisabled()) {
        result = true;

    } else {
        result = AiAttack_GetStealthChance(infiltrator, target, ORDER_AWAIT_DISABLE_UNIT) >=
                 AiAttack_GetMinimumStealthChance(infiltrator);
    }

    return result;
}

bool AiAttack_CanAttack(UnitInfo* attacker, const SpottedUnit& target) {
    const Point position = target.GetLastPosition();

    if (attacker->GetUnitType() == COMMANDO) {
        if (Task_IsAdjacent(target, attacker->grid_x, attacker->grid_y) &&
            AiAttack_IsStealthActionWorthy(attacker, target)) {
            return true;
        }

        if (!attacker->IsVisibleToTeam(target.GetUnitTeam())) {
            return false;
        }
    }

    return AiAttack_IsValidAttackTarget(attacker, target) &&
           Access_IsWithinAttackRange(attacker, position.x, position.y,
                                      attacker->GetBaseValues()->GetAttribute(ATTRIB_RANGE));
}

bool AiAttack_FindAttackSupport(const SpottedUnit& target, SmartList<UnitInfo>* units, uint16_t team,
                                int32_t caution_level) {
    const ResourceID target_type = target.GetUnitType();
    bool result = false;

    if (target.IsVisible() && GameManager_IsActiveTurn(team)) {
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            if ((*it).team == team && (*it).shots > 0 && Task_IsReadyToTakeOrders(it->Get()) &&
                !TaskStealthOperation::HoldsFire(it->Get()) && !TaskAttack::HoldsFire(it->Get()) &&
                AiAttack_CanAttack(it->Get(), target)) {
                if ((target_type != LANDMINE && target_type != SEAMINE) ||
                    (*it).GetBaseValues()->GetAttribute(ATTRIB_ATTACK_RADIUS) > 0 ||
                    Ai_GetDefinitionTurns((*it).GetUnitType()) < 6) {
                    Point position((*it).grid_x, (*it).grid_y);

                    if (((*it).GetBaseValues()->GetAttribute(ATTRIB_MOVE_AND_FIRE) &&
                         ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_AVERAGE) ||
                        (AiPlayer_Teams[team].GetDamagePotential(it->Get(), position, caution_level) < (*it).hits)) {
                        if (!AiAttack_ProcessAttack(it->Get(), target)) {
                            AILOG(log, "Support by {} id {} at [{},{}] on {} id {} at [{},{}] was not ordered.",
                                  ResourceManager_GetUnit((*it).GetUnitType()).GetId(), (*it).GetId(), (*it).grid_x + 1,
                                  (*it).grid_y + 1, ResourceManager_GetUnit(target_type).GetId(), target.GetUnitId(),
                                  target.GetLastPositionX() + 1, target.GetLastPositionY() + 1);
                        }

                        result = true;
                    }
                }
            }
        }
    }

    return result;
}

int32_t AiAttack_EstimateAttackValue(UnitValues* values, int32_t hits, int32_t predicted_damage) {
    return ((values->GetAttribute(ATTRIB_HITS) + predicted_damage - hits) * values->GetAttribute(ATTRIB_TURNS)) /
           values->GetAttribute(ATTRIB_HITS);
}

bool AiAttack_IsAttackProfitable(UnitInfo* friendly_unit, const SpottedUnit& target, int32_t damage_to_friendly,
                                 int32_t caution_level, int32_t damage_to_enemy, bool is_desperation_attack) {
    bool result;
    int32_t projected_damage = AiPlayer_CalculateProjectedDamage(friendly_unit, target, caution_level);

    damage_to_friendly =
        AiAttack_EstimateAttackValue(friendly_unit->GetBaseValues(), friendly_unit->hits, damage_to_friendly);

    if (damage_to_friendly > 0) {
        damage_to_enemy -=
            (projected_damage * damage_to_friendly) / friendly_unit->GetBaseValues()->GetAttribute(ATTRIB_TURNS);
    }

    if (damage_to_enemy > 0) {
        damage_to_enemy = AiAttack_EstimateAttackValue(target.GetValues(), target.GetHits(), damage_to_enemy);

    } else {
        damage_to_enemy = 0;
    }

    if (is_desperation_attack && damage_to_enemy > 0) {
        result = true;

    } else if (damage_to_friendly < damage_to_enemy) {
        result = true;

    } else {
        result = false;
    }

    return result;
}

bool AiAttack_IsAttackProfitable(UnitInfo* friendly_unit, const SpottedUnit& target, int32_t damage_to_friendly,
                                 int32_t caution_level, bool is_desperation_attack) {
    int32_t projected_damage = AiPlayer_Teams[friendly_unit->team].GetPredictedAttack(target, caution_level);

    return AiAttack_IsAttackProfitable(friendly_unit, target, damage_to_friendly, caution_level, projected_damage,
                                       is_desperation_attack);
}

// an idle unit is a derelict, and one in sight may already be dying
static bool AiAttack_IsAttackable(const SpottedUnit& target) {
    bool result = !target.IsIdle() && target.GetHits() > 0;

    if (result && target.IsVisible()) {
        UnitInfo* const unit = target.GetVisibleUnit();

        result = unit->GetOrderState() != ORDER_STATE_DESTROY && unit->GetOrder() != ORDER_EXPLODE;
    }

    return result;
}

// the cooldown of a target, which counts down by two each time it is read; it is kept on the target's unit, so a
// record whose unit died out of sight has none
static int32_t AiAttack_TakeAttackTargetCooldown(const SpottedUnit& target) {
    UnitInfo* const unit = target.GetUnit();
    int32_t result = 0;

    if (unit) {
        uint32_t ai_state_bits = unit->GetAiStateBits();

        result = ai_state_bits & UnitInfo::AI_STATE_TARGET_COOLDOWN_MASK;

        if (result) {
            ai_state_bits &= ~UnitInfo::AI_STATE_TARGET_COOLDOWN_MASK;

            if (result > 2) {
                ai_state_bits |= result - 2;
            }

            unit->SetAiStateBits(ai_state_bits);
        }
    }

    return result;
}

SpottedUnit* AiAttack_SelectTargetToAttack(UnitInfo* unit, int32_t range, int32_t scan, int32_t caution_level,
                                           bool mode) {
    SpottedUnit* spotted_unit = nullptr;
    UnitValues* base_values = unit->GetBaseValues();
    int32_t minimum_score = 0;
    uint16_t unit_team = unit->team;
    int16_t** damage_potential_map = nullptr;
    int32_t minimum_damage = 32000;
    int32_t unit_scan = base_values->GetAttribute(ATTRIB_SCAN);
    int32_t unit_range = base_values->GetAttribute(ATTRIB_RANGE);
    uint8_t surface_type = ResourceManager_GetUnit(unit->GetUnitType()).GetLandType();
    Point unit_position;
    int32_t distance;

    unit_scan = std::min(unit_scan, unit_range);
    unit_scan = unit_scan * unit_scan;
    unit_range = unit_range * unit_range;

    range = range * range;
    scan = scan * scan;

    for (auto it = AiPlayer_Teams[unit->team].GetSpottedUnits().Begin(),
              it_end = AiPlayer_Teams[unit->team].GetSpottedUnits().End();
         it != it_end; ++it) {
        const ResourceID target_type = (*it).GetUnitType();

        if (AiAttack_IsAttackable(*it)) {
            unit_position = (*it).GetLastPosition();
            distance = Access_GetSquaredDistance(unit, unit_position);

            if (distance <= range) {
                if ((*it).IsVisible() || distance <= scan) {
                    if (unit->GetUnitType() == COMMANDO && !unit->IsVisibleToTeam((*it).GetUnitTeam())) {
                        if (!AiAttack_IsStealthActionWorthy(unit, *it)) {
                            continue;
                        }

                    } else if (!AiAttack_IsValidAttackTarget(unit, *it)) {
                        continue;
                    }

                    if (((*it).IsVisible() || ((target_type != COMMANDO || unit->GetUnitType() == INFANTRY ||
                                                unit->GetUnitType() == COMMANDO) &&
                                               (target_type != SUBMARNE || unit->GetUnitType() == CORVETTE))) &&
                        (!(*it).IsDisabled() || ((*it).GetUnitFlags() & STATIONARY) ||
                         unit->GetUnitType() == COMMANDO ||
                         ResourceManager_GetSettings()->GetNumericValue("opponent") < OPPONENT_TYPE_EXPERT)) {
                        if (!(*it).IsVisible() && !(*it).IsStealthy() && UnitsManager_TeamInfo[unit_team].heat_map &&
                            UnitsManager_TeamInfo[unit_team].heat_map->GetComplete(unit_position.x, unit_position.y)) {
                            continue;
                        }

                        if ((target_type != LANDMINE && target_type != SEAMINE) ||
                            base_values->GetAttribute(ATTRIB_ATTACK_RADIUS) > 0 ||
                            Ai_GetDefinitionTurns(unit->GetUnitType()) < 6) {
                            if ((*it).IsVisible() ||
                                AiPlayer_TerrainDistanceField->GetMinimumRange(unit_position, surface_type) <=
                                    static_cast<uint32_t>(unit_scan)) {
                                if (AiPlayer_TerrainDistanceField->GetMinimumRange(unit_position, surface_type) <=
                                    static_cast<uint32_t>(unit_range)) {
                                    int32_t score;
                                    int32_t damage_potential;

                                    if (mode) {
                                        score = AiAttack_TakeAttackTargetCooldown(*it) << 7;

                                    } else {
                                        score = 0;
                                    }

                                    score |= AiAttack_GetTargetFlags(unit, *it);

                                    if (caution_level > CAUTION_LEVEL_NONE && !damage_potential_map) {
                                        damage_potential_map =
                                            AiPlayer_Teams[unit->team].GetDamagePotentialMap(unit, caution_level);
                                    }

                                    if (damage_potential_map) {
                                        damage_potential = damage_potential_map[unit_position.x][unit_position.y];

                                        if (damage_potential < unit->hits) {
                                            damage_potential = 0;
                                        }

                                    } else {
                                        damage_potential = 0;
                                    }

                                    if (!spotted_unit ||
                                        (score <= minimum_score &&
                                         (score != minimum_score || (damage_potential <= minimum_damage &&
                                                                     (damage_potential != minimum_damage ||
                                                                      spotted_unit->GetHits() >= (*it).GetHits()))))) {
                                        spotted_unit = it->Get();
                                        minimum_score = score;
                                        minimum_damage = damage_potential;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    return spotted_unit;
}

int32_t AiAttack_GetAttackPotential(UnitInfo* attacker, const SpottedUnit& target) {
    int32_t result;

    if (AiAttack_IsValidSabotageTarget(attacker, target)) {
        result = (AiAttack_GetStealthChance(attacker, target, ORDER_AWAIT_DISABLE_UNIT) * target.GetHits()) / 100;

    } else {
        result = UnitsManager_GetAttackDamage(attacker, target.GetUnitType(), target.GetValues(), 0);
    }

    return result;
}

// the cooldown bits of a target are kept on its unit, so a record whose unit died out of sight takes none
void AiAttack_SetAttackTargetCooldown(const SpottedUnit& target) {
    UnitInfo* const unit = target.GetUnit();

    if (unit) {
        unit->ChangeAiStateBits(UnitInfo::AI_STATE_TARGET_COOLDOWN_MASK, true);
    }
}

bool AiAttack_EvaluateAttack(UnitInfo* unit, bool mode) {
    bool consider_cooldown;
    bool result;

    if (GameManager_PlayMode != PLAY_MODE_UNKNOWN && !TaskStealthOperation::HoldsFire(unit)) {
        if ((unit->ammo > 0) && GameManager_IsActiveTurn(unit->team)) {
            if (unit->shots > 0 || !unit->GetBaseValues()->GetAttribute(ATTRIB_MOVE_AND_FIRE)) {
                if (unit->delayed_reaction || Ai_GetReactionState() == AI_REACTION_STATE_ANIMATIONS_ACTIVE) {
                    SmartPointer<Task> wait_to_attack_task(new (std::nothrow) TaskWaitToAttack(unit));

                    TaskManager.AppendTask(*wait_to_attack_task);

                    result = Ai_GetReactionState() == AI_REACTION_STATE_ANIMATIONS_ACTIVE;

                } else {
                    if (unit->GetOrder() == ORDER_MOVE_TO_ATTACK &&
                        !Access_GetAttackTarget(unit, unit->move_to_grid_x, unit->move_to_grid_y)) {
                        UnitsManager_SetNewOrder(unit, ORDER_REQUEST_COMMAND, ORDER_AWAIT, ORDER_STATE_EXECUTING_ORDER);
                    }

                    if (Task_IsReadyToTakeOrders(unit)) {
                        SmartPointer<SpottedUnit> spotted_unit;

                        if (Randomizer_Generate(2)) {
                            consider_cooldown = true;

                        } else {
                            consider_cooldown = false;
                        }

                        spotted_unit = TaskAttack::FindStrikeTarget(unit);

                        if (spotted_unit && AiAttack_CanAttack(unit, *spotted_unit)) {
                            // the strike has weighed its losses
                            mode = false;

                        } else if (TaskAttack::HoldsFire(unit)) {
                            spotted_unit = nullptr;

                        } else {
                            spotted_unit =
                                AiAttack_SelectTargetToAttack(unit, unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE),
                                                              0, CAUTION_LEVEL_NONE, consider_cooldown);
                        }

                        if (spotted_unit) {
                            const ResourceID target_type = spotted_unit->GetUnitType();

                            if (unit->GetUnitType() == COMMANDO &&
                                AiAttack_IsValidSabotageTarget(unit, *spotted_unit) &&
                                !Task_IsAdjacent(*spotted_unit, unit->grid_x, unit->grid_y)) {
                                result = false;

                            } else if (spotted_unit->IsVisible() && spotted_unit->GetVisibleUnit()->AreTherePins()) {
                                AILOG(log, "Attack by {} id {} at [{},{}] waits, {} id {} at [{},{}] has {} pins.",
                                      ResourceManager_GetUnit(unit->GetUnitType()).GetId(), unit->GetId(),
                                      unit->grid_x + 1, unit->grid_y + 1, ResourceManager_GetUnit(target_type).GetId(),
                                      spotted_unit->GetUnitId(), spotted_unit->GetLastPositionX() + 1,
                                      spotted_unit->GetLastPositionY() + 1, spotted_unit->GetVisibleUnit()->pin_count);

                                SmartPointer<Task> wait_to_attack_task(new (std::nothrow) TaskWaitToAttack(unit));

                                TaskManager.AppendTask(*wait_to_attack_task);

                                result = true;

                            } else {
                                if (ResourceManager_GetSettings()->GetNumericValue("opponent") <
                                    OPPONENT_TYPE_APPRENTICE) {
                                    mode = false;
                                }

                                if (mode && unit->speed > 0 &&
                                    (!unit->GetBaseValues()->GetAttribute(ATTRIB_MOVE_AND_FIRE) ||
                                     ResourceManager_GetSettings()->GetNumericValue("opponent") <
                                         OPPONENT_TYPE_AVERAGE) &&
                                    (spotted_unit->GetValues()->GetAttribute(ATTRIB_TURNS) <
                                         unit->GetBaseValues()->GetAttribute(ATTRIB_TURNS) ||
                                     unit->shots * UnitsManager_GetAttackDamage(unit, target_type,
                                                                                spotted_unit->GetValues(), 0) <
                                         spotted_unit->GetHits())) {
                                    int32_t damage_potential = AiPlayer_Teams[unit->team].GetDamagePotential(
                                        unit, Point(unit->grid_x, unit->grid_y), CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);

                                    if (damage_potential >= unit->hits) {
                                        if (AiAttack_FindAttackSupport(*spotted_unit, &UnitsManager_MobileAirUnits,
                                                                       unit->team,
                                                                       CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE) ||
                                            AiAttack_FindAttackSupport(*spotted_unit, &UnitsManager_MobileLandSeaUnits,
                                                                       unit->team,
                                                                       CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE)) {
                                            AILOG(log,
                                                  "Attack by {} id {} at [{},{}] on {} id {} at [{},{}] "
                                                  "waits for support.",
                                                  ResourceManager_GetUnit(unit->GetUnitType()).GetId(), unit->GetId(),
                                                  unit->grid_x + 1, unit->grid_y + 1,
                                                  ResourceManager_GetUnit(target_type).GetId(),
                                                  spotted_unit->GetUnitId(), spotted_unit->GetLastPositionX() + 1,
                                                  spotted_unit->GetLastPositionY() + 1);

                                            return true;
                                        }

                                        if (!AiAttack_IsAttackProfitable(unit, *spotted_unit, damage_potential,
                                                                         CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, false) &&
                                            !AiAttack_DecideDesperationAttack(unit, *spotted_unit)) {
                                            if (Task_RetreatIfNecessary(nullptr, unit,
                                                                        Ai_DetermineCautionLevel(unit))) {
                                                if (consider_cooldown) {
                                                    AiAttack_SetAttackTargetCooldown(*spotted_unit);
                                                }

                                                return false;
                                            }
                                        }
                                    }
                                }

                                result = AiAttack_ProcessAttack(unit, *spotted_unit);

                                if (!result) {
                                    AILOG(log,
                                          "Attack by {} id {} at [{},{}] on {} id {} at [{},{}] was not ordered, "
                                          "range {}, target {} sight.",
                                          ResourceManager_GetUnit(unit->GetUnitType()).GetId(), unit->GetId(),
                                          unit->grid_x + 1, unit->grid_y + 1,
                                          ResourceManager_GetUnit(target_type).GetId(), spotted_unit->GetUnitId(),
                                          spotted_unit->GetLastPositionX() + 1, spotted_unit->GetLastPositionY() + 1,
                                          unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE),
                                          spotted_unit->IsVisible() ? "in" : "out of");
                                }
                            }

                        } else {
                            result = false;
                        }

                    } else {
                        result = false;
                    }
                }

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

bool AiAttack_EvaluateAssault(UnitInfo* unit, Task* task,
                              void (*result_callback)(Task* task, UnitInfo* unit, char result)) {
    bool result;

    if (unit && unit->shots > 0 && unit->speed > 0 && unit->hits > 0 &&
        !UnitInfo_IsStealthUnitType(unit->GetUnitType())) {
        if (Task_IsReadyToTakeOrders(unit)) {
            SmartPointer<SpottedUnit> spotted_unit;
            uint16_t unit_team = unit->team;
            int32_t caution_level = CAUTION_LEVEL_AVOID_REACTION_FIRE;
            UnitValues* unit_values = unit->GetBaseValues();
            int32_t unit_range;
            int32_t unit_speed;

            if (unit->GetUnitType() == COMMANDO) {
                unit_range = 1;

            } else {
                unit_range = unit_values->GetAttribute(ATTRIB_RANGE);
            }

            unit_speed = unit->speed;

            if (unit_speed >= 1) {
                if (!unit_values->GetAttribute(ATTRIB_MOVE_AND_FIRE) ||
                    ResourceManager_GetSettings()->GetNumericValue("opponent") < OPPONENT_TYPE_AVERAGE) {
                    caution_level = CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;
                }

                spotted_unit = AiAttack_SelectTargetToAttack(unit, unit_range + unit_speed,
                                                             unit_values->GetAttribute(ATTRIB_SCAN) + unit_speed,
                                                             caution_level, true);

                if (spotted_unit) {
                    const ResourceID target_type = spotted_unit->GetUnitType();
                    int32_t distance = Access_GetSquaredDistance(unit, spotted_unit->GetLastPosition());

                    if (!spotted_unit->IsVisible()) {
                        unit_range = std::min(unit_range, unit_values->GetAttribute(ATTRIB_SCAN));
                    }

                    if (distance <= unit_range * unit_range ||
                        (unit->GetUnitType() == COMMANDO && AiAttack_CanAttack(unit, *spotted_unit))) {
                        result = AiAttack_EvaluateAttack(unit);

                    } else if ((!spotted_unit->IsDisabled() ||
                                ResourceManager_GetSettings()->GetNumericValue("opponent") < OPPONENT_TYPE_EXPERT) &&
                               (AiAttack_FindAttackSupport(*spotted_unit, &UnitsManager_MobileAirUnits, unit_team,
                                                           CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE) ||
                                AiAttack_FindAttackSupport(*spotted_unit, &UnitsManager_MobileLandSeaUnits, unit_team,
                                                           CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE))) {
                        result = true;

                    } else {
                        if (!unit_values->GetAttribute(ATTRIB_MOVE_AND_FIRE)) {
                            int32_t target_range = spotted_unit->GetAttackRange() + unit_speed;

                            target_range = target_range * target_range;

                            if (target_range <= distance && unit->shots > 0 &&
                                Access_IsValidAttackTargetType(target_type, unit->GetUnitType()) &&
                                !AiAttack_DecideDesperationAttack(unit, *spotted_unit)) {
                                unit_speed = unit->speed - (unit_values->GetAttribute(ATTRIB_SPEED) /
                                                            unit_values->GetAttribute(ATTRIB_ROUNDS));

                                if (unit_speed < 1) {
                                    return false;
                                }
                            }
                        }

                        Point site;
                        int32_t unit_shots = unit->shots;
                        int32_t projected_damage;
                        int32_t attack_potential;
                        int32_t damage_potential;
                        bool is_site_found;

                        if (!unit_values->GetAttribute(ATTRIB_MOVE_AND_FIRE)) {
                            unit->shots = 0;
                        }

                        if (AiAttack_IsValidSabotageTarget(unit, *spotted_unit)) {
                            is_site_found = AiAttack_ChooseSiteToSabotage(unit, *spotted_unit, &site, &projected_damage,
                                                                          caution_level);

                        } else {
                            is_site_found =
                                AiAttack_ChooseSiteForAttacker(unit, spotted_unit->GetLastPosition(), &site,
                                                               &projected_damage, caution_level, unit_range, true);
                        }

                        unit->shots = unit_shots;

                        if (is_site_found) {
                            distance =
                                (Access_GetApproximateDistance(unit->grid_x - site.x, unit->grid_y - site.y) + 1) / 2;

                            if (distance > (unit->speed / 2) && caution_level < CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE) {
                                caution_level = CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;

                                projected_damage = AiPlayer_Teams[unit_team].GetDamagePotential(
                                    unit, site, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
                            }

                            attack_potential = AiAttack_GetAttackPotential(unit, *spotted_unit);

                            if (projected_damage < unit->hits || caution_level == CAUTION_LEVEL_AVOID_REACTION_FIRE) {
                                damage_potential = projected_damage;

                            } else {
                                damage_potential = AiPlayer_Teams[unit_team].GetDamagePotential(
                                    unit, site, CAUTION_LEVEL_AVOID_REACTION_FIRE);
                            }

                            unit_shots = 0;

                            if (damage_potential < unit->hits) {
                                if (unit_values->GetAttribute(ATTRIB_MOVE_AND_FIRE)) {
                                    unit_shots = unit->shots;

                                } else {
                                    unit_shots = ((unit->speed - distance) * unit_values->GetAttribute(ATTRIB_ROUNDS)) /
                                                 unit_values->GetAttribute(ATTRIB_SPEED);
                                }

                                if (unit_shots > unit->shots) {
                                    unit_shots = unit->shots;
                                }
                            }

                            if (projected_damage < unit->hits && caution_level > CAUTION_LEVEL_AVOID_REACTION_FIRE) {
                                unit_shots +=
                                    std::min(unit_values->GetAttribute(ATTRIB_ROUNDS), (unit->ammo - unit_shots));
                            }

                            attack_potential = attack_potential * unit_shots;

                            if (projected_damage > attack_potential || projected_damage >= unit->hits) {
                                if (ResourceManager_GetSettings()->GetNumericValue("opponent") <
                                    OPPONENT_TYPE_APPRENTICE) {
                                    AiAttack_SetAttackTargetCooldown(*spotted_unit);

                                    result = Task_RetreatIfNecessary(task, unit, Ai_DetermineCautionLevel(unit));

                                    return result;
                                }

                                if ((spotted_unit->GetValues()->GetAttribute(ATTRIB_TURNS) <
                                         unit_values->GetAttribute(ATTRIB_TURNS) ||
                                     attack_potential < spotted_unit->GetHits()) &&
                                    !AiAttack_DecideDesperationAttack(unit, *spotted_unit) &&
                                    !AiAttack_IsAttackProfitable(unit, *spotted_unit, projected_damage, caution_level,
                                                                 false)) {
                                    bool is_profitable = false;

                                    if (caution_level == CAUTION_LEVEL_AVOID_REACTION_FIRE) {
                                        caution_level = CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;

                                        projected_damage = AiPlayer_Teams[unit_team].GetDamagePotential(
                                            unit, site, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);

                                        if (AiAttack_IsAttackProfitable(unit, *spotted_unit, projected_damage,
                                                                        CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, 0x00)) {
                                            is_profitable = true;
                                        }
                                    }

                                    if (!is_profitable) {
                                        AiAttack_SetAttackTargetCooldown(*spotted_unit);

                                        result = Task_RetreatIfNecessary(task, unit, Ai_DetermineCautionLevel(unit));

                                        return result;
                                    }
                                }

                                if (projected_damage >= unit->hits) {
                                    if (AiAttack_FindAttackSupport(*spotted_unit, &UnitsManager_MobileAirUnits,
                                                                   unit_team, CAUTION_LEVEL_NONE) ||
                                        AiAttack_FindAttackSupport(*spotted_unit, &UnitsManager_MobileLandSeaUnits,
                                                                   unit_team, CAUTION_LEVEL_NONE)) {
                                        return true;
                                    }

                                    if (attack_potential < spotted_unit->GetHits()) {
                                        if (spotted_unit->IsRefusingFrontalAttacks()) {
                                            AiAttack_SetAttackTargetCooldown(*spotted_unit);

                                            return Task_RetreatIfNecessary(task, unit, Ai_DetermineCautionLevel(unit));
                                        }

                                        SmartPointer<Task> frontal_attack_task(new (std::nothrow) TaskFrontalAttack(
                                            unit_team, &*spotted_unit, caution_level));

                                        TaskManager.AppendTask(*frontal_attack_task);

                                        return true;
                                    }

                                    caution_level = CAUTION_LEVEL_NONE;
                                }
                            }

                            if (unit->GetTask() != task) {
                                unit->AddTask(task);
                            }

                            SmartPointer<Task> move_task(
                                new (std::nothrow) TaskMove(unit, task, 0, caution_level, site, result_callback));

                            unit->attack_site = site;

                            TaskManager.AppendTask(*move_task);

                            result = true;

                        } else {
                            AiAttack_SetAttackTargetCooldown(*spotted_unit);

                            result = false;
                        }
                    }

                } else {
                    result = false;
                }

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

/* The attack that the unit serves, also on a move and while it waits to attack.
 */
TaskAttack* AiAttack_GetAttackTask(UnitInfo* unit) {
    Task* task = nullptr;

    for (auto it = unit->GetTasks().Begin(), it_end = unit->GetTasks().End(); it != it_end && !task; ++it) {
        if ((*it).GetType() != TaskType_TaskWaitToAttack) {
            task = it->Get();
        }
    }

    while (task) {
        int32_t task_type = task->GetType();

        if (task_type != TaskType_TaskAttack) {
            if (task_type == TaskType_TaskMove || task_type == TaskType_TaskFindPath ||
                task_type == TaskType_TaskKillUnit) {
                task = task->GetParent();

            } else {
                task = nullptr;
                break;
            }

        } else {
            break;
        }
    }

    // The loop only leaves `task` non-null when its type is TaskType_TaskAttack.
    return static_cast<TaskAttack*>(task);
}

/* Moves the unit toward the nearest attack leader of at least the given priority. A unit that gets no nearer follows
 * only while it is within a turn's move of the leader.
 */
bool AiAttack_FollowAttacker(Task* task, UnitInfo* unit, uint16_t task_priority) {
    SmartPointer<UnitInfo> leader;
    bool is_execution_phase = false;
    TaskAttack* attack_task = nullptr;
    int32_t distance;
    int32_t minimum_distance{INT32_MAX};
    bool result;

    for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
         it != it_end; ++it) {
        if ((*it).team == unit->team) {
            attack_task = AiAttack_GetAttackTask(it->Get());

            if (attack_task) {
                if (!is_execution_phase || attack_task->IsExecutionPhase()) {
                    if (attack_task->ComparePriority(task_priority) <= 0) {
                        distance = Access_GetSquaredDistance(unit, it->Get());

                        if (!leader || distance < minimum_distance ||
                            (!is_execution_phase && attack_task->IsExecutionPhase())) {
                            minimum_distance = distance;
                            leader = *it;
                            is_execution_phase = attack_task->IsExecutionPhase();
                        }
                    }
                }
            }
        }
    }

    for (auto it = UnitsManager_MobileAirUnits.Begin(), it_end = UnitsManager_MobileAirUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == unit->team) {
            attack_task = AiAttack_GetAttackTask(it->Get());

            if (attack_task) {
                if (!is_execution_phase || attack_task->IsExecutionPhase()) {
                    if (attack_task->ComparePriority(task_priority) <= 0) {
                        distance = Access_GetSquaredDistance(unit, it->Get());

                        if (!leader || distance < minimum_distance ||
                            (!is_execution_phase && attack_task->IsExecutionPhase())) {
                            minimum_distance = distance;
                            leader = *it;
                            is_execution_phase = attack_task->IsExecutionPhase();
                        }
                    }
                }
            }
        }
    }

    if (leader) {
        Point target_location;
        auto info_map = AiPlayer_Teams[unit->team].GetInfoMap();
        Point unit_position(unit->grid_x, unit->grid_y);
        ResourceID transporter_type = INVALID_ID;
        const std::vector<Point> claimed_sites = TaskMove::GetClaimedSites(unit);

        if (unit->flags & MOBILE_LAND_UNIT) {
            if (Task_GetReadyUnitsCount(unit->team, AIRTRANS) > 0) {
                transporter_type = AIRTRANS;

            } else if (Task_GetReadyUnitsCount(unit->team, SEATRANS) > 0) {
                transporter_type = SEATRANS;
            }
        }

        TransporterMap map(unit, 0x02, CAUTION_LEVEL_NONE, transporter_type);
        const int32_t caution_level = Task_GetWaitingCautionLevel(unit, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
        int16_t** damage_potential_map = AiPlayer_Teams[unit->team].GetDamagePotentialMap(unit, caution_level);
        const int32_t unit_hits = (caution_level == CAUTION_LEVEL_AVOID_ALL_DAMAGE) ? 1 : unit->hits;
        int32_t range = Access_GetApproximateDistance(&*leader, unit) / 2;

        target_location = unit_position;

        for (int32_t i = 1; i < range; ++i) {
            --unit_position.x;
            ++unit_position.y;

            for (int32_t direction = 0; direction < 8; direction += 2) {
                for (int32_t j = 0; j < i * 2; ++j) {
                    unit_position += DIRECTION_OFFSETS[direction];

                    if (unit_position.x >= 0 && unit_position.x < ResourceManager_MapSize.x && unit_position.y >= 0 &&
                        unit_position.y < ResourceManager_MapSize.y) {
                        if (!damage_potential_map ||
                            damage_potential_map[unit_position.x][unit_position.y] < unit_hits) {
                            distance = Access_GetApproximateDistance(unit_position.x - leader->grid_x,
                                                                     unit_position.y - leader->grid_y) /
                                       2;

                            if (distance < range && (!info_map || !(info_map[unit_position.x][unit_position.y] &
                                                                    INFO_MAP_CLEAR_OUT_ZONE))) {
                                if (map.Search(unit_position) &&
                                    Access_IsAccessible(unit->GetUnitType(), unit->team, unit_position.x,
                                                        unit_position.y, AccessModifier_SameClassBlocks) &&
                                    std::find(claimed_sites.begin(), claimed_sites.end(), unit_position) ==
                                        claimed_sites.end()) {
                                    target_location = unit_position;
                                    range = distance;
                                }
                            }
                        }
                    }
                }
            }
        }

        if (target_location.x != unit->grid_x || target_location.y != unit->grid_y) {
            SmartPointer<TaskMove> move_task(new (std::nothrow)
                                                 TaskMove(unit, task, 0, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE,
                                                          target_location, &TaskTransport_MoveFinishedCallback));

            move_task->SetFinishOnArrival(true);

            TaskManager.AppendTask(*move_task);

            result = true;

        } else {
            result = Access_GetApproximateDistance(&*leader, unit) / 2 <=
                     unit->GetBaseValues()->GetAttribute(ATTRIB_SPEED);
        }

    } else {
        result = false;
    }

    return result;
}

bool AiAttack_IsReadyToMove(UnitInfo* unit) {
    return unit->GetOrder() == ORDER_MOVE && unit->GetOrderState() != ORDER_STATE_EXECUTING_ORDER;
}

uint32_t AiAttack_GetTargetFlags(UnitInfo* attacker, const SpottedUnit& target) {
    const ResourceID target_type = target.GetUnitType();
    UnitValues* const target_values = target.GetValues();
    uint32_t result = 0;

    if (target.GetAmmo() > 0 && !target.IsDisabled()) {
        if (target_values->GetAttribute(ATTRIB_ATTACK) > 35) {
            result += 0x38;

        } else {
            result = (target_values->GetAttribute(ATTRIB_ATTACK) / 8) * 8;
        }
    }

    if (target.IsVisible()) {
        result += 0x80;
    }

    if (target.GetUnitTeam() == PLAYER_TEAM_ALIEN) {
        result += 0x08;
    }

    if (attacker) {
        if (AiAttack_IsValidSabotageTarget(attacker, target)) {
            result += AiAttack_GetStealthChance(attacker, target, ORDER_AWAIT_DISABLE_UNIT) / 13;

            if (!(target.GetUnitFlags() & STATIONARY)) {
                result += 0x40;
            }

        } else {
            result += AiAttack_GetTargetWorth(attacker, target);

            if (attacker->shots * UnitsManager_GetAttackDamage(attacker, target_type, target_values, 0) >=
                target.GetHits()) {
                result += 0x40;

                if (target_type == REPAIR || target_type == MININGST || target_type == SCANNER ||
                    target_type == RADAR || target_type == GREENHSE) {
                    result += 0x38;
                }
            }
        }
    }

    result = 0xFF - result;

    return result;
}

uint32_t AiAttack_GetTargetWorth(UnitInfo* attacker, const SpottedUnit& target) {
    UnitValues* const target_values = target.GetValues();
    uint32_t result;

    if (AiAttack_IsValidAttackTarget(attacker, target) && target.GetHits() > 0) {
        int32_t value = (attacker->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) *
                         UnitsManager_GetAttackDamage(attacker, target.GetUnitType(), target_values, 0) *
                         Ai_GetStrengthInTurns(target) * 7) /
                        (target.GetHits() * 12);

        if (value >= 1) {
            if (value <= 7) {
                result = value;

            } else {
                result = 7;
            }

        } else {
            result = 1;
        }

    } else {
        result = 0;
    }

    return result;
}

/* Eco-spheres and mining stations of a team that is ahead of team in score are priority targets. Destroying an
 * eco-sphere takes the points it stored from its team's score, and the score leader is ahead of every other team.
 */
bool AiAttack_IsPriorityTarget(const SpottedUnit& target, uint16_t team) {
    return (target.GetUnitType() == GREENHSE || target.GetUnitType() == MININGST) &&
           UnitsManager_TeamInfo[target.GetUnitTeam()].team_points > UnitsManager_TeamInfo[team].team_points;
}

// the attacker may fire at the target where the team saw it last
bool AiAttack_IsValidAttackTarget(UnitInfo* attacker, const SpottedUnit& target) {
    return Access_IsValidAttackTarget(attacker->GetUnitType(), attacker->flags, target.GetUnitType(),
                                      target.GetUnitFlags(), target.GetLastPosition());
}
