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

#include "access.hpp"

#include <algorithm>
#include <array>
#include <vector>

#include "ai.hpp"
#include "ailog.hpp"
#include "buildmenu.hpp"
#include "game_manager.hpp"
#include "hash.hpp"
#include "heatmap.hpp"
#include "paths_manager.hpp"
#include "quickbuild.hpp"
#include "remote.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "survey.hpp"
#include "unit.hpp"
#include "unitevents.hpp"
#include "units_manager.hpp"
#include "world.hpp"

enum {
    TARGET_CLASS_NONE = 0x0,
    TARGET_CLASS_LAND_STEALTH = 0x1,
    TARGET_CLASS_SEA_STEALTH = 0x2,
    TARGET_CLASS_LAND = 0x4,
    TARGET_CLASS_WATER = 0x8,
    TARGET_CLASS_AIR = 0x10
};

static const SmartList<UnitInfo>* Access_UnitsLists[] = {&UnitsManager_MobileLandSeaUnits, &UnitsManager_MobileAirUnits,
                                                         &UnitsManager_StationaryUnits, &UnitsManager_GroundCoverUnits,
                                                         &UnitsManager_ParticleUnits};

static SmartList<UnitInfo>* const Access_ReactorLists[] = {&UnitsManager_MobileLandSeaUnits,
                                                           &UnitsManager_MobileAirUnits, &UnitsManager_StationaryUnits};

struct AccessHaltReactor {
    UnitInfo* unit;
    int32_t range;
    int32_t damage;
};

struct AccessHaltMover {
    UnitInfo* unit;
    std::vector<Point> cells;
    std::vector<AccessHaltReactor> reactors;
};

static void Access_EmergencyStop(UnitInfo* unit);
static void Access_AddHaltMover(UnitInfo* unit, std::vector<AccessHaltMover>& movers);
static bool Access_IsDeadlyHaltCell(const AccessHaltMover& mover, Point cell);
static void Access_HaltOnEnemySight(UnitInfo* unit);
static bool Access_UpdateGroupSpeed(UnitInfo* unit);
static bool Access_IsValidAttackTargetTypeEx(ResourceID attacker, ResourceID target, uint32_t target_flags);
static bool Access_IsValidAttackTargetEx(ResourceID attacker, ResourceID target, uint32_t target_flags, Point point);
static void Access_ProcessGroupAirPath(UnitInfo* unit);

bool Access_SetUnitDestination(int32_t grid_x, int32_t grid_y, int32_t target_grid_x, int32_t target_grid_y,
                               bool mode) {
    SmartPointer<UnitInfo> unit;
    const auto units = Hash_MapHash[Point(target_grid_x, target_grid_y)];

    if (units) {
        // the end node must be cached in case Hash_MapHash.Remove() deletes the list
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            if ((*it).flags & (MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) {
                if ((*it).GetOrder() == ORDER_IDLE) {
                    continue;
                }

                if ((*it).HasMoveOrder() && (*it).GetOrderState() != ORDER_STATE_EXECUTING_ORDER &&
                    (*it).path != nullptr && (*it).grid_x == target_grid_x && (*it).grid_y == target_grid_y &&
                    !(*it).path->IsInPath(grid_x - target_grid_x, grid_y - target_grid_y)) {
                    return true;

                } else {
                    return false;
                }

            } else {
                if ((*it).GetUnitType() == BRIDGE) {
                    unit = (*it);
                }
            }
        }
    }

    if (unit != nullptr) {
        if (unit->GetOrder() == ORDER_AWAIT) {
            if (mode) {
                UnitsManager_SetNewOrderInt(&*unit, ORDER_MOVE, ORDER_STATE_LOWER);
            } else {
                UnitsManager_SetNewOrderInt(&*unit, ORDER_MOVE, ORDER_STATE_ELEVATE);
            }
        }

        return true;

    } else {
        return false;
    }
}

uint32_t Access_IsAccessible(ResourceID unit_type, uint16_t team, int32_t grid_x, int32_t grid_y, uint32_t flags) {
    uint32_t unit_flags;
    uint32_t result;

    unit_flags = ResourceManager_GetUnit(unit_type).GetFlags();

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        result = 4;

        if (!(flags & AccessModifier_IgnoreSurfaceClass)) {
            uint8_t surface_type = Access_GetModifiedSurfaceType(grid_x, grid_y);

            if ((surface_type & SURFACE_TYPE_WATER) && (unit_flags & MOBILE_LAND_UNIT) && unit_type != SURVEYOR) {
                result = 4 + 8;
            }

            const auto units = Hash_MapHash[Point(grid_x, grid_y)];

            if (units) {
                // the end node must be cached in case Hash_MapHash.Remove() deletes the list
                for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                    if ((*it).IsVisibleToTeam(team) || (flags & AccessModifier_IgnoreVisibility) ||
                        ((*it).IsDetectedByTeam(team) && ((*it).flags & STATIONARY)) ||
                        (*it).IsBuildSiteVisibleToTeam(team)) {
                        if ((*it).GetOrder() != ORDER_IDLE || ((*it).flags & STATIONARY)) {
                            if (unit_flags & MOBILE_AIR_UNIT) {
                                if ((flags & AccessModifier_SameClassBlocks) ||
                                    ((flags & AccessModifier_EnemySameClassBlocks) && (*it).team != team)) {
                                    if ((*it).flags & MOBILE_AIR_UNIT) {
                                        return 0;
                                    }
                                }
                            } else {
                                if ((flags & AccessModifier_SameClassBlocks) ||
                                    ((flags & AccessModifier_EnemySameClassBlocks) && (*it).team != team)) {
                                    if ((*it).flags & (MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) {
                                        return 0;
                                    }

                                    // landed air units and air transports lowering a unit block land and sea units
                                    if (((*it).flags & MOBILE_AIR_UNIT) &&
                                        (!((*it).flags & HOVERING) || UnitsManager_IsLoweringUnit(it->Get()))) {
                                        return 0;
                                    }
                                }

                                if ((unit_flags & STATIONARY) && unit_type != CNCT_4W &&
                                    (((*it).GetUnitType() == BRIDGE) ||
                                     ((*it).GetUnitType() >= LRGRUBLE && (*it).GetUnitType() <= SMLCONES) ||
                                     (*it).GetUnitType() == LANDMINE || (*it).GetUnitType() == SEAMINE)) {
                                    return 0;
                                }

                                if ((*it).flags & STATIONARY) {
                                    if (Access_IsBlockingStationaryUnit(*it, team)) {
                                        return 0;
                                    }

                                    switch ((*it).GetUnitType()) {
                                        case ROAD: {
                                            if (unit_type == ROAD) {
                                                return 0;

                                            } else {
                                                result = 2;
                                            }
                                        } break;

                                        case BRIDGE: {
                                            result = 4;

                                            if (unit_flags & MOBILE_LAND_UNIT) {
                                                result = 2;

                                                if ((*it).IsBridgeElevated() &&
                                                    (flags & AccessModifier_MovesUnderBridge)) {
                                                    surface_type = SURFACE_TYPE_WATER;

                                                } else {
                                                    surface_type = SURFACE_TYPE_LAND;
                                                }

                                            } else {
                                                if (!(*it).IsBridgeElevated() &&
                                                    (flags & AccessModifier_MovesUnderBridge)) {
                                                    surface_type = SURFACE_TYPE_LAND;

                                                } else {
                                                    surface_type = SURFACE_TYPE_WATER;
                                                }
                                            }
                                        } break;

                                        case LRGRUBLE:
                                        case SMLRUBLE: {
                                            surface_type = SURFACE_TYPE_LAND;
                                        } break;

                                        case LRGSLAB:
                                        case SMLSLAB: {
                                            if (unit_type == ROAD) {
                                                return 0;

                                            } else {
                                                result = 2;
                                            }
                                        } break;

                                        case CNCT_4W: {
                                            if (unit_type == CNCT_4W) {
                                                return 0;

                                            } else if ((unit_flags & STATIONARY) && (*it).team != team &&
                                                       unit_type != WTRPLTFM && unit_type != BRIDGE &&
                                                       unit_type != ROAD) {
                                                return 0;
                                            }

                                        } break;

                                        case WTRPLTFM: {
                                            surface_type = SURFACE_TYPE_LAND;
                                            result = 4;
                                        } break;
                                    }
                                }
                            }
                        }
                    }
                }
            }

            if (!(ResourceManager_GetUnit(unit_type).GetLandType() & surface_type)) {
                result = 0;
            }
        }

    } else {
        result = 0;
    }

    return result;
}

bool Access_FindReachableSpotInt(ResourceID unit_type, UnitInfo* unit, int16_t* grid_x, int16_t* grid_y,
                                 int32_t range_limit, int32_t mode, int32_t direction) {
    UnitValues* unit_values;
    int16_t offset_x{0};
    int16_t offset_y{0};

    unit_values = unit->GetBaseValues();

    switch (direction) {
        case 0: {
            offset_x = 1;
            offset_y = 0;
        } break;

        case 1: {
            offset_x = 0;
            offset_y = 1;
        } break;

        case 2: {
            offset_x = -1;
            offset_y = 0;
        } break;

        case 3: {
            offset_x = 0;
            offset_y = -1;
        } break;

        default: {
            SDL_assert(0);
        } break;
    }

    for (int32_t i = 0; i < range_limit; ++i) {
        if (*grid_x >= 0 && *grid_x < ResourceManager_MapSize.x && *grid_y >= 0 &&
            *grid_y < ResourceManager_MapSize.y) {
            switch (mode) {
                case 0: {
                    if (Access_IsAccessible(unit_type, unit->team, *grid_x, *grid_y, AccessModifier_SameClassBlocks)) {
                        return true;
                    }
                } break;

                case 1: {
                    if (Access_GetAttackTarget(unit, *grid_x, *grid_y)) {
                        return Access_IsWithinAttackRange(unit, *grid_x, *grid_y,
                                                          unit_values->GetAttribute(ATTRIB_RANGE));
                    }
                } break;
            }
        }

        *grid_x += offset_x;
        *grid_y += offset_y;
    }

    return false;
}

void Access_InitUnitStealthStatus(SmartList<UnitInfo>& units, bool reset_visibility) {
    if (reset_visibility) {
        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            (*it).InitStealthStatus();
        }
    }
}

void Access_InitStealthMaps(bool reset_visibility) {
    Access_InitUnitStealthStatus(UnitsManager_GroundCoverUnits, reset_visibility);
    Access_InitUnitStealthStatus(UnitsManager_MobileLandSeaUnits, reset_visibility);
    Access_InitUnitStealthStatus(UnitsManager_MobileAirUnits, reset_visibility);
    Access_InitUnitStealthStatus(UnitsManager_ParticleUnits, reset_visibility);
    Access_InitUnitStealthStatus(UnitsManager_StationaryUnits, reset_visibility);

    for (uint16_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE && UnitsManager_TeamInfo[team].heat_map) {
            UnitsManager_TeamInfo[team].heat_map->Clear();
        }
    }
}

bool Access_IsSurveyorOverlayActive(UnitInfo* unit) {
    bool result;

    if (unit->GetOrder() != ORDER_IDLE && unit->team == GameManager_PlayerTeam) {
        result = unit->GetUnitType() == SURVEYOR;
    } else {
        result = false;
    }

    return result;
}

bool Access_IsWithinScanRange(UnitInfo* unit, int32_t grid_x, int32_t grid_y, int32_t scan_range) {
    int32_t scan_area = (scan_range * 64) * (scan_range * 64);
    int32_t radius_x = ((grid_x - unit->grid_x) * 64);
    int32_t radius_y = ((grid_y - unit->grid_y) * 64);
    int32_t grid_area = radius_x * radius_x + radius_y * radius_y;

    return grid_area <= scan_area;
}

int32_t Access_GetSquaredDistance(int32_t grid_x, int32_t grid_y) { return grid_x * grid_x + grid_y * grid_y; }

int32_t Access_GetSquaredDistance(Point position1, Point position2) {
    position1 -= position2;

    return position1.x * position1.x + position1.y * position1.y;
}

int32_t Access_GetSquaredDistance(UnitInfo* unit, Point position) {
    position.x -= unit->grid_x;
    position.y -= unit->grid_y;

    return position.x * position.x + position.y * position.y;
}

int32_t Access_GetSquaredDistance(UnitInfo* unit1, UnitInfo* unit2) {
    Point distance;

    distance.x = unit1->grid_x - unit2->grid_x;
    distance.y = unit1->grid_y - unit2->grid_y;

    return distance.x * distance.x + distance.y * distance.y;
}

int32_t Access_GetApproximateDistance(int32_t distance_x, int32_t distance_y) {
    int32_t result;

    distance_x = labs(distance_x);
    distance_y = labs(distance_y);

    if (distance_x >= distance_y) {
        result = 2 * distance_x + distance_y;
    } else {
        result = 2 * distance_y + distance_x;
    }

    return result;
}

int32_t Access_GetApproximateDistance(Point point1, Point point2) {
    return Access_GetApproximateDistance(point1.x - point2.x, point1.y - point2.y);
}

int32_t Access_GetApproximateDistance(UnitInfo* unit1, UnitInfo* unit2) {
    return Access_GetApproximateDistance(unit1->grid_x - unit2->grid_x, unit1->grid_y - unit2->grid_y);
}

static bool Access_IsWithinAttackRange(ResourceID unit_type, Point cell, Point pixel, int32_t grid_x, int32_t grid_y,
                                       int32_t attack_range) {
    int32_t distance_x;
    int32_t distance_y;
    int32_t distance;
    int32_t ratio_x;
    int32_t ratio_y;
    bool result;

    attack_range *= 64;
    attack_range *= attack_range;
    distance_x = (grid_x - cell.x) * 64;
    distance_y = (grid_y - cell.y) * 64;
    distance = distance_x * distance_x + distance_y * distance_y;

    if (distance > attack_range) {
        result = false;
    } else {
        if (unit_type != SUBMARNE && unit_type != CORVETTE) {
            result = true;
        } else {
            distance = std::max(labs(distance_x), labs(distance_y)) / 64;

            if (distance > 0) {
                ratio_x = (distance_x << 16) / distance;
                ratio_y = (distance_y << 16) / distance;
                distance_x = ratio_x + (pixel.x << 16);
                distance_y = ratio_y + (pixel.y << 16);

                for (; --distance; distance_x += ratio_x, distance_y += ratio_y) {
                    uint8_t surface_type;

                    surface_type = Access_GetSurfaceType((distance_x >> 16) >> 6, (distance_y >> 16) >> 6);

                    if (surface_type != SURFACE_TYPE_WATER && surface_type != SURFACE_TYPE_COAST) {
                        return false;
                    }
                }

                result = true;

            } else {
                result = true;
            }
        }
    }

    return result;
}

bool Access_IsWithinAttackRange(UnitInfo* unit, int32_t grid_x, int32_t grid_y, int32_t attack_range) {
    return Access_IsWithinAttackRange(unit->GetUnitType(), Point(unit->grid_x, unit->grid_y), Point(unit->x, unit->y),
                                      grid_x, grid_y, attack_range);
}

bool Access_IsWithinAttackRange(ResourceID unit_type, Point cell, int32_t grid_x, int32_t grid_y,
                                int32_t attack_range) {
    return Access_IsWithinAttackRange(unit_type, cell, Point(cell.x * 64 + 32, cell.y * 64 + 32), grid_x, grid_y,
                                      attack_range);
}

bool Access_FindReachableSpot(ResourceID unit_type, UnitInfo* unit, int16_t* grid_x, int16_t* grid_y, int32_t range,
                              int32_t exclusion_zone, int32_t mode) {
    for (int32_t i = 1; i <= range; ++i) {
        --*grid_x;
        --*grid_y;

        if (Access_FindReachableSpotInt(unit_type, unit, grid_x, grid_y, exclusion_zone + 2 * i, mode, 0) ||
            Access_FindReachableSpotInt(unit_type, unit, grid_x, grid_y, exclusion_zone + 2 * i, mode, 1) ||
            Access_FindReachableSpotInt(unit_type, unit, grid_x, grid_y, exclusion_zone + 2 * i, mode, 2) ||
            Access_FindReachableSpotInt(unit_type, unit, grid_x, grid_y, exclusion_zone + 2 * i, mode, 3)) {
            return true;
        }
    }

    return false;
}

uint32_t Access_GetAttackTargetGroup(UnitInfo* unit) {
    uint32_t result{TARGET_CLASS_NONE};

    if (unit->GetBaseValues()->GetAttribute(ATTRIB_ATTACK) == 0 || unit->GetOrder() == ORDER_DISABLE) {
        result = TARGET_CLASS_NONE;

    } else {
        switch (unit->GetUnitType()) {
            case COMMANDO:
            case INFANTRY: {
                result = TARGET_CLASS_LAND_STEALTH | TARGET_CLASS_LAND | TARGET_CLASS_WATER;
            } break;

            case CORVETTE: {
                result = TARGET_CLASS_SEA_STEALTH | TARGET_CLASS_WATER;
            } break;

            case GUNTURRT:
            case ARTYTRRT:
            case ANTIMSSL:
            case SCOUT:
            case TANK:
            case ARTILLRY:
            case ROCKTLCH:
            case MISSLLCH:
            case FASTBOAT:
            case BATTLSHP:
            case MSSLBOAT:
            case BOMBER:
            case JUGGRNT:
            case ALNTANK:
            case ALNASGUN: {
                result = TARGET_CLASS_LAND | TARGET_CLASS_WATER;
            } break;

            case SUBMARNE: {
                result = TARGET_CLASS_WATER;
            } break;

            case ANTIAIR:
            case SP_FLAK:
            case FIGHTER: {
                result = TARGET_CLASS_AIR;
            } break;

            case ALNPLANE: {
                result = TARGET_CLASS_LAND | TARGET_CLASS_WATER | TARGET_CLASS_AIR;
            } break;

            case LANDMINE:
            case SEAMINE: {
                result = TARGET_CLASS_NONE;
            } break;

            default: {
                SDL_assert(0);
            } break;
        }
    }

    return result;
}

bool Access_IsVisibleOnHeatMap(UnitInfo* const unit, const uint16_t team) {
    return UnitsManager_TeamInfo[team].heat_map && UnitsManager_TeamInfo[team].heat_map->IsVisible(unit);
}

// a unit whose scan also finds units under water
bool Access_IsStealthSeaDetector(ResourceID unit_type) { return unit_type == CORVETTE; }

// a unit whose scan also finds commandos
bool Access_IsStealthLandDetector(ResourceID unit_type) { return unit_type == COMMANDO || unit_type == INFANTRY; }

uint32_t Access_OnCellRevealed(const UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    const uint16_t team = unit->team;
    const int32_t map_offset = ResourceManager_MapSize.x * grid_y + grid_x;
    uint32_t revealed_target_class = TARGET_CLASS_NONE;

    Ai_SetInfoMapPoint(Point(grid_x, grid_y), team);

    if (team == GameManager_PlayerTeam) {
        ResourceManager_MinimapFov[map_offset] = ResourceManager_Minimap[map_offset];
    }

    // Spot all units at this cell
    const auto units = Hash_MapHash[Point(grid_x, grid_y)];

    if (units) {
        // the end node must be cached in case Hash_MapHash.Remove() deletes the list
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            // Only a unit that was hidden here and is visible once DrawStealth() has run counts as newly uncovered.
            // Both halves matter: a unit that was already visible is not news, and DrawStealth() leaves a stealth unit
            // hidden when the matching stealth coverage is missing. Testing visibility after the loop cannot tell
            // these apart, which is why the accumulation lives here and is reported back through the return value.
            if (!(*it).IsVisibleToTeam(team)) {
                (*it).DrawStealth(team);

                if ((*it).IsVisibleToTeam(team) && (*it).team != team) {
                    revealed_target_class |= Access_GetAttackTargetGroup(it->Get());
                }
            }
        }
    }

    return revealed_target_class;
}

void Access_OnCellHidden(const UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    const uint16_t team = unit->team;
    const int32_t map_offset = ResourceManager_MapSize.x * grid_y + grid_x;

    Ai_UpdateMineMap(Point(grid_x, grid_y), team);

    if (team == GameManager_PlayerTeam) {
        ResourceManager_MinimapFov[map_offset] =
            ResourceManager_DarkeningColorIndexTable[ResourceManager_Minimap[map_offset]];
    }

    const auto units = Hash_MapHash[Point(grid_x, grid_y)];

    if (units) {
        // the end node must be cached in case Hash_MapHash.Remove() deletes the list
        auto it = units->Begin();
        auto end = units->End();

        if (it != end) {
            if ((GameManager_DisplayButtonRange || GameManager_DisplayButtonScan) &&
                GameManager_LockedUnits.GetCount()) {
                GameManager_UpdateDrawBounds();
            }

            for (; it != end; ++it) {
                if (!Access_IsVisibleOnHeatMap(it->Get(), team)) {
                    (*it).Draw(team);
                }
            }
        }
    }
}

void Access_OnSeaStealthRevealed(const UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    const uint16_t team = unit->team;
    const auto units = Hash_MapHash[Point(grid_x, grid_y)];

    if (units) {
        // the end node must be cached in case Hash_MapHash.Remove() deletes the list
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            if (UnitsManager_IsUnitUnderWater(it->Get())) {
                (*it).SpotByTeam(team);
            }
        }
    }
}

void Access_OnLandStealthRevealed(const UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    const uint16_t team = unit->team;
    const auto units = Hash_MapHash[Point(grid_x, grid_y)];

    if (units) {
        // the end node must be cached in case Hash_MapHash.Remove() deletes the list
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            if ((*it).GetUnitType() == COMMANDO) {
                (*it).SpotByTeam(team);
            }
        }
    }
}

uint32_t Access_UpdateMapStatusAddUnit(UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    uint32_t result = TARGET_CLASS_NONE;
    const uint16_t team = unit->team;
    HeatMap* heat_map = UnitsManager_TeamInfo[team].heat_map.get();

    // Check stealth states before Add() to detect transitions for target class accumulation. The complete map needs no
    // such flag: its transition spans a per-unit visibility change that only the reveal callout can observe, so that
    // accumulation happens inside Access_OnCellRevealed() and arrives through revealed_target_class.
    const bool sea_stealth_was_zero = (heat_map->GetStealthSea(grid_x, grid_y) == 0);
    const bool land_stealth_was_zero = (heat_map->GetStealthLand(grid_x, grid_y) == 0);
    uint32_t revealed_target_class = TARGET_CLASS_NONE;

    // Add() handles all increment logic and invokes callouts for side effects
    heat_map->Add(unit, grid_x, grid_y, &revealed_target_class);

    // Accumulate target classes for sea stealth transition (callout already spotted units)
    if (Access_IsStealthSeaDetector(unit->GetUnitType()) && sea_stealth_was_zero) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if (UnitsManager_IsUnitUnderWater(it->Get()) && unit->team != (*it).team) {
                    result |= Access_GetAttackTargetGroup(it->Get());
                }
            }
        }
    }

    // Accumulate target classes for land stealth transition (callout already spotted units)
    if (Access_IsStealthLandDetector(unit->GetUnitType()) && land_stealth_was_zero) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).GetUnitType() == COMMANDO && unit->team != (*it).team) {
                    result |= Access_GetAttackTargetGroup(it->Get());
                }
            }
        }
    }

    // Target classes for the complete map transition, accumulated by the reveal callout for the units it uncovered
    result |= revealed_target_class;

    return result;
}

void Access_UpdateMapStatusRemoveUnit(UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    HeatMap* heat_map = UnitsManager_TeamInfo[unit->team].heat_map.get();

    // Remove() handles all decrement logic and invokes callouts for side effects
    heat_map->Remove(unit, grid_x, grid_y);
}

void Access_DrawUnit(UnitInfo* unit) {
    if (GameManager_AllVisible) {
        for (uint16_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
            if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE) {
                unit->SpotByTeam(team);
            }
        }
    }

    for (uint16_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE && UnitsManager_TeamInfo[team].heat_map) {
            HeatMap* heat_map = UnitsManager_TeamInfo[team].heat_map.get();

            if (heat_map->GetStealthSea(unit->grid_x, unit->grid_y) && UnitsManager_IsUnitUnderWater(unit)) {
                unit->SpotByTeam(team);
            }

            if (unit->GetUnitType() == COMMANDO) {
                if (heat_map->GetStealthLand(unit->grid_x, unit->grid_y)) {
                    unit->SpotByTeam(team);
                }
            }

            if (Access_IsVisibleOnHeatMap(unit, team)) {
                unit->DrawStealth(team);

            } else {
                unit->Draw(team);
            }
        }
    }
}

uint32_t Access_GetTargetClass(UnitInfo* unit) {
    uint32_t result;

    if (unit->GetUnitType() == COMMANDO || UnitsManager_IsUnitUnderWater(unit)) {
        for (uint16_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
            if (unit->team != team && UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE &&
                unit->IsVisibleToTeam(team)) {
                if (unit->GetUnitType() == COMMANDO) {
                    result = TARGET_CLASS_LAND;
                } else {
                    result = TARGET_CLASS_WATER;
                }

                return result;
            }
        }

        if (unit->GetUnitType() == COMMANDO) {
            result = TARGET_CLASS_LAND_STEALTH;
        } else {
            result = TARGET_CLASS_SEA_STEALTH;
        }

    } else {
        if (unit->flags & MOBILE_AIR_UNIT) {
            result = TARGET_CLASS_AIR;

        } else if (unit->flags & MOBILE_SEA_UNIT) {
            result = TARGET_CLASS_WATER;

        } else {
            result = TARGET_CLASS_LAND;
        }
    }

    return result;
}

void Access_EmergencyStop(UnitInfo* unit) {
    UnitEventEmergencyStop* unit_event = new (std::nothrow) UnitEventEmergencyStop(unit);

    UnitEvent_UnitEvents.PushBack(*unit_event);

    unit->emergency_stop_queued = true;
}

void Access_AddHaltMover(UnitInfo* unit, std::vector<AccessHaltMover>& movers) {
    if (unit->GetOrder() == ORDER_MOVE && unit->path != nullptr &&
        (unit->GetOrderState() == ORDER_STATE_IN_PROGRESS || unit->GetOrderState() == ORDER_STATE_IN_TRANSITION)) {
        AccessHaltMover mover;

        mover.unit = unit;

        unit->path->GetCells(unit, mover.cells);

        for (SmartList<UnitInfo>* units : Access_ReactorLists) {
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                const int32_t damage = UnitsManager_GetReactionDamage(it->Get(), unit);

                if (damage > 0) {
                    mover.reactors.push_back({it->Get(), (*it).GetBaseValues()->GetAttribute(ATTRIB_RANGE), damage});
                }
            }
        }

        movers.push_back(std::move(mover));
    }
}

bool Access_IsDeadlyHaltCell(const AccessHaltMover& mover, Point cell) {
    int32_t damage = 0;

    for (const AccessHaltReactor& reactor : mover.reactors) {
        if (Access_IsWithinAttackRange(reactor.unit, cell.x, cell.y, reactor.range) &&
            Access_IsValidAttackTarget(reactor.unit, mover.unit, cell)) {
            damage += reactor.damage;

            if (damage >= mover.unit->hits) {
                return true;
            }
        }
    }

    return false;
}

void Access_HaltOnEnemySight(UnitInfo* unit) {
    std::vector<AccessHaltMover> movers;
    size_t last_index = 0;
    size_t halt_index = 0;

    if (unit->GetUnitList()) {
        for (auto it = unit->GetUnitList()->Begin(), it_end = unit->GetUnitList()->End(); it != it_end; ++it) {
            Access_AddHaltMover(it->Get(), movers);
        }

    } else {
        Access_AddHaltMover(unit, movers);
    }

    for (const AccessHaltMover& mover : movers) {
        last_index = std::max(last_index, mover.cells.size() - 1);
    }

    for (size_t index = 0; index <= last_index; ++index) {
        bool is_safe = true;

        for (const AccessHaltMover& mover : movers) {
            if (Access_IsDeadlyHaltCell(mover, mover.cells[std::min(index, mover.cells.size() - 1)])) {
                is_safe = false;
                break;
            }
        }

        if (is_safe) {
            halt_index = index;
            break;
        }
    }

    for (const AccessHaltMover& mover : movers) {
        if (halt_index > 0 && halt_index < mover.cells.size() - 1) {
            AILOG(log, "Access: {} at [{},{}] halts at [{},{}].",
                  ResourceManager_GetUnit(mover.unit->GetUnitType()).GetSingularName().data(), mover.unit->grid_x + 1,
                  mover.unit->grid_y + 1, mover.cells[halt_index].x + 1, mover.cells[halt_index].y + 1);

            mover.unit->path->SetHaltCell(mover.cells[halt_index]);

        } else if (halt_index > 0) {
            mover.unit->path->ClearHaltCell();

        } else {
            mover.unit->path->ClearHaltCell();

            Access_EmergencyStop(mover.unit);
        }
    }
}

void Access_UpdateMapStatus(UnitInfo* unit, bool mode) {
    if (unit->GetOrder() != ORDER_DISABLE) {
        if ((unit->GetUnitType() == SURVEYOR || unit->GetUnitType() == MINELAYR || unit->GetUnitType() == SEAMNLYR ||
             unit->GetUnitType() == COMMANDO) &&
            mode) {
            Survey_SurveyArea(unit, 1);
        }

        if (GameManager_AllVisible) {
            for (uint16_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
                if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE) {
                    unit->SpotByTeam(team);
                }
            }

        } else if (unit->GetOrder() != ORDER_IDLE) {
            if (mode) {
                Access_DrawUnit(unit);

            } else {
                for (int32_t team = PLAYER_TEAM_GRAY; team >= PLAYER_TEAM_RED; --team) {
                    unit->Draw(team);
                }
            }

            if ((unit->flags & SELECTABLE) && UnitsManager_TeamInfo[unit->team].team_type != TEAM_TYPE_NONE) {
                uint32_t enemy_target_class = TARGET_CLASS_NONE;
                int32_t scan = unit->GetBaseValues()->GetAttribute(ATTRIB_SCAN);
                Rect zone;

                if (unit->GetOrder() == ORDER_DISABLE) {
                    scan = 0;
                }

                rect_init(&zone, unit->grid_x - scan, unit->grid_y - scan, unit->grid_x + scan, unit->grid_y + scan);

                if (zone.ulx < 0) {
                    zone.ulx = 0;
                }

                if (zone.uly < 0) {
                    zone.uly = 0;
                }

                if (zone.lrx > ResourceManager_MapSize.x - 1) {
                    zone.lrx = ResourceManager_MapSize.x - 1;
                }

                if (zone.lry > ResourceManager_MapSize.y - 1) {
                    zone.lry = ResourceManager_MapSize.y - 1;
                }

                for (int32_t grid_y = zone.uly; grid_y <= zone.lry; ++grid_y) {
                    for (int32_t grid_x = zone.ulx; grid_x <= zone.lrx; ++grid_x) {
                        if (Access_IsWithinScanRange(unit, grid_x, grid_y, scan)) {
                            if (mode) {
                                enemy_target_class |= Access_UpdateMapStatusAddUnit(unit, grid_x, grid_y);

                            } else {
                                Access_UpdateMapStatusRemoveUnit(unit, grid_x, grid_y);
                            }
                        }
                    }
                }

                bool is_halt_evaluated = false;

                if (enemy_target_class != TARGET_CLASS_NONE &&
                    (UnitsManager_TeamInfo[unit->team].team_type == TEAM_TYPE_COMPUTER ||
                     ((UnitsManager_TeamInfo[unit->team].team_type == TEAM_TYPE_PLAYER ||
                       UnitsManager_TeamInfo[unit->team].team_type == TEAM_TYPE_REMOTE) &&
                      UnitsManager_TeamInfo[unit->team].enemy_halt)) &&
                    unit->GetOrder() != ORDER_AWAIT) {
                    uint32_t friendly_target_class = Access_GetTargetClass(unit);

                    if (unit->GetUnitList()) {
                        for (auto it = unit->GetUnitList()->Begin(), it_end = unit->GetUnitList()->End(); it != it_end;
                             ++it) {
                            friendly_target_class |= Access_GetTargetClass(it->Get());
                        }
                    }

                    if (friendly_target_class & enemy_target_class) {
                        AILOG(log, "Access: {} at [{},{}] spotted enemies",
                              ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data(), unit->grid_x + 1,
                              unit->grid_y + 1);

                        Access_HaltOnEnemySight(unit);

                        is_halt_evaluated = true;
                    }
                }

                if (!is_halt_evaluated && mode && unit->path != nullptr &&
                    unit->path->IsHaltCell(Point(unit->grid_x, unit->grid_y))) {
                    unit->path->ClearHaltCell();

                    Access_EmergencyStop(unit);
                }
            }
        }
    }
}

void Access_UpdateUnitVisibilityStatus(SmartList<UnitInfo>& units) {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        Access_UpdateMapStatus(it->Get(), true);
    }
}

void Access_UpdateVisibilityStatus(bool all_visible, bool reset_visibility) {
    GameManager_AllVisible = all_visible;
    Access_InitStealthMaps(reset_visibility);

    if (!GameManager_AllVisible) {
        Access_UpdateUnitVisibilityStatus(UnitsManager_MobileAirUnits);
        Access_UpdateUnitVisibilityStatus(UnitsManager_GroundCoverUnits);
        Access_UpdateUnitVisibilityStatus(UnitsManager_MobileLandSeaUnits);
        Access_UpdateUnitVisibilityStatus(UnitsManager_StationaryUnits);
        Access_UpdateUnitVisibilityStatus(UnitsManager_ParticleUnits);
    }

    Access_UpdateMinimapFogOfWar(GameManager_PlayerTeam, all_visible);
    GameManager_UpdateDrawBounds();
}

void Access_UpdateMinimapFogOfWar(uint16_t team, bool all_visible, bool ignore_team_heat_map) {
    const uint32_t map_cell_count{static_cast<uint32_t>(ResourceManager_MapSize.x * ResourceManager_MapSize.y)};

    memcpy(ResourceManager_MinimapFov, ResourceManager_Minimap, map_cell_count);

    if (!all_visible && UnitsManager_TeamInfo[team].heat_map) {
        const auto& cells = UnitsManager_TeamInfo[team].heat_map->GetCells();

        for (uint32_t i = 0; i < map_cell_count; ++i) {
            if (cells[i].complete == 0 || ignore_team_heat_map) {
                ResourceManager_MinimapFov[i] = ResourceManager_DarkeningColorIndexTable[ResourceManager_MinimapFov[i]];
            }
        }
    }
}

void Access_UpdateResourcesTotal(Complex* complex) {
    Cargo inventory;

    complex->material = 0;
    complex->fuel = 0;
    complex->gold = 0;
    complex->power = 0;
    complex->workers = 0;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetComplex() == complex) {
            inventory = Cargo_GetNetProduction(it->Get(), false);
            inventory += Cargo_GetInventory(it->Get());

            complex->material += inventory.raw;
            complex->fuel += inventory.fuel;
            complex->gold += inventory.gold;
            complex->power += inventory.power;
            complex->workers += inventory.life;
        }
    }
}

uint8_t Access_GetSurfaceType(int32_t grid_x, int32_t grid_y) {
    uint8_t result;

    auto world = ResourceManager_GetActiveWorld();

    if (world) {
        result = world->GetSurfaceType(grid_x, grid_y);
    } else {
        result = SURFACE_TYPE_NONE;
    }

    return result;
}

uint8_t Access_GetModifiedSurfaceType(const int32_t grid_x, const int32_t grid_y, const bool mode) {
    uint8_t surface_type = Access_GetSurfaceType(grid_x, grid_y);

    if (surface_type == SURFACE_TYPE_WATER || surface_type == SURFACE_TYPE_COAST) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                const auto unit_type = (*it).GetUnitType();

                if (mode) {
                    // for sea units a bridge covered grid cell shall be reported as water surface
                    if (unit_type == WTRPLTFM) {
                        surface_type = SURFACE_TYPE_LAND;
                        break;

                    } else if (unit_type == BRIDGE) {
                        break;
                    }

                } else {
                    // for land units both a water platform and a bridge covered grid cell shall be reported as land
                    // surface
                    if (unit_type == WTRPLTFM || unit_type == BRIDGE) {
                        surface_type = SURFACE_TYPE_LAND;
                        break;
                    }
                }
            }
        }
    }

    return surface_type;
}

uint8_t Access_GetModifiedSurfaceTypeExcludingUnit(const int32_t grid_x, const int32_t grid_y,
                                                   const UnitInfo* exclude_unit, const bool mode) {
    uint8_t surface_type = Access_GetSurfaceType(grid_x, grid_y);

    if (surface_type == SURFACE_TYPE_WATER || surface_type == SURFACE_TYPE_COAST) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // The end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                // Skip the unit being destroyed
                if (it->Get() == exclude_unit) {
                    continue;
                }

                // Skip units that have already been destroyed
                if ((*it).hits == 0) {
                    continue;
                }

                const auto unit_type = (*it).GetUnitType();

                if (mode) {
                    // For sea units a bridge covered grid cell shall be reported as water surface
                    if (unit_type == WTRPLTFM) {
                        surface_type = SURFACE_TYPE_LAND;
                        break;

                    } else if (unit_type == BRIDGE) {
                        break;
                    }

                } else {
                    // For land units both a water platform and a bridge covered grid cell shall be reported as land
                    // surface
                    if (unit_type == WTRPLTFM || unit_type == BRIDGE) {
                        surface_type = SURFACE_TYPE_LAND;
                        break;
                    }
                }
            }
        }
    }

    return surface_type;
}

bool Access_IsAnyLandPresent(int32_t grid_x, int32_t grid_y, uint32_t flags) {
    bool result;

    if (((flags & BUILDING) && (Access_GetSurfaceType(grid_x + 1, grid_y) == SURFACE_TYPE_LAND ||
                                Access_GetSurfaceType(grid_x, grid_y + 1) == SURFACE_TYPE_LAND ||
                                Access_GetSurfaceType(grid_x + 1, grid_y + 1) == SURFACE_TYPE_LAND)) ||
        Access_GetSurfaceType(grid_x, grid_y) == SURFACE_TYPE_LAND) {
        result = true;

    } else {
        result = false;
    }

    return result;
}

bool Access_IsFullyLandCovered(int32_t grid_x, int32_t grid_y, uint32_t flags) {
    bool result;

    if ((!(flags & BUILDING) || (Access_GetSurfaceType(grid_x + 1, grid_y) == SURFACE_TYPE_LAND &&
                                 Access_GetSurfaceType(grid_x, grid_y + 1) == SURFACE_TYPE_LAND &&
                                 Access_GetSurfaceType(grid_x + 1, grid_y + 1) == SURFACE_TYPE_LAND)) &&
        Access_GetSurfaceType(grid_x, grid_y) == SURFACE_TYPE_LAND) {
        result = true;

    } else {
        result = false;
    }

    return result;
}

UnitInfo* Access_GetRemovableRubble(uint16_t team, int32_t grid_x, int32_t grid_y) {
    UnitInfo* unit = nullptr;

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).GetUnitType() == SMLRUBLE) {
                    unit = it->Get();
                    break;
                }

                if ((*it).GetUnitType() == LRGRUBLE) {
                    for (int32_t y = (*it).grid_y; y <= (*it).grid_y + 1; ++y) {
                        for (int32_t x = (*it).grid_x; x <= (*it).grid_x + 1; ++x) {
                            if (x != grid_x || y != grid_y) {
                                if (!Access_IsAccessible(BULLDOZR, team, x, y, AccessModifier_SameClassBlocks)) {
                                    return nullptr;
                                }
                            }
                        }
                    }

                    unit = it->Get();
                    break;
                }
            }
        }
    }

    return unit;
}

int32_t Access_FindUnitInUnitList(UnitInfo* unit) {
    int32_t result;

    result = -1;

    for (uint32_t i = 0; i < std::size(Access_UnitsLists); ++i) {
        if (Access_UnitsLists[i]->Find(*unit) != Access_UnitsLists[i]->End()) {
            result = static_cast<int32_t>(i);
            break;
        }
    }

    return result;
}

bool Access_IsTeamInUnitList(uint16_t team, SmartList<UnitInfo>& units) {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).team == team) {
            return true;
        }
    }

    return false;
}

bool Access_IsTeamInUnitLists(uint16_t team) {
    return Access_IsTeamInUnitList(team, UnitsManager_MobileLandSeaUnits) ||
           Access_IsTeamInUnitList(team, UnitsManager_MobileAirUnits) ||
           Access_IsTeamInUnitList(team, UnitsManager_StationaryUnits);
}

/* Whether a click may select the unit for the team: a selectable unit on the map that the team sees, and for another
 * team's unit one that is not exploding.
 */
static bool Access_IsCellSelectionCandidate(UnitInfo& unit, uint16_t team) {
    bool result = (unit.flags & SELECTABLE) && unit.GetOrder() != ORDER_IDLE;

    if (result && unit.team != team) {
        result = (unit.IsVisibleToTeam(team) || GameManager_MaxSpy) && unit.GetOrder() != ORDER_EXPLODE &&
                 unit.GetOrderState() != ORDER_STATE_DESTROY;

    } else if (result) {
        result = unit.GetId() != UnitInfo::NO_ID;
    }

    return result;
}

/* Ground cover that units stand on: everything but mines.
 */
static bool Access_IsCarryingCover(const UnitInfo& unit) {
    return (unit.flags & GROUND_COVER) && unit.GetUnitType() != LANDMINE && unit.GetUnitType() != SEAMINE;
}

/* The units of a cell that clicks select for the team, in the order of the clicks. The team's units come first, then
 * the other teams' units, then ground cover. The team's own ground cover is left out while a unit the team sees stands
 * on it, so a bridge, water platform, road or landing pad that carries a unit cannot be selected and blown up. The map
 * hash keeps its order: every machine of a network game simulates from it.
 */
static std::vector<UnitInfo*> Access_GetCellSelectionUnits(int32_t grid_x, int32_t grid_y, uint16_t team) {
    std::vector<UnitInfo*> own_units;
    std::vector<UnitInfo*> other_units;
    std::vector<UnitInfo*> own_covers;
    std::vector<UnitInfo*> other_covers;
    bool is_occupied = false;

    if (grid_x < 0 || grid_x >= ResourceManager_MapSize.x || grid_y < 0 || grid_y >= ResourceManager_MapSize.y) {
        return own_units;
    }

    const auto units = Hash_MapHash[Point(grid_x, grid_y)];

    if (units) {
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            UnitInfo* unit = it->Get();

            if (!Access_IsCellSelectionCandidate(*unit, team)) {
                continue;
            }

            /* a construction tape stands for the builder of its building
             */
            if (unit->GetUnitType() == LRGTAPE || unit->GetUnitType() == SMLTAPE) {
                unit = unit->GetParent();

                if (!unit) {
                    continue;
                }
            }

            const bool is_cover = unit->flags & GROUND_COVER;
            std::vector<UnitInfo*>& group = is_cover ? (unit->team == team ? own_covers : other_covers)
                                                     : (unit->team == team ? own_units : other_units);

            if (std::find(group.begin(), group.end(), unit) == group.end()) {
                group.push_back(unit);
            }

            if (!is_cover && !((unit->flags & MOBILE_AIR_UNIT) && (unit->flags & HOVERING))) {
                is_occupied = true;
            }
        }
    }

    std::vector<UnitInfo*> candidates(own_units);

    candidates.insert(candidates.end(), other_units.begin(), other_units.end());

    for (UnitInfo* cover : own_covers) {
        if (!is_occupied || !Access_IsCarryingCover(*cover)) {
            candidates.push_back(cover);
        }
    }

    candidates.insert(candidates.end(), other_covers.begin(), other_covers.end());

    return candidates;
}

/* The unit a click on a cell selects for the team: the one after the selected unit among the units of the cell, or the
 * first of them when the selected unit is not one of them.
 */
UnitInfo* Access_GetCellSelection(UnitInfo* selected, int32_t grid_x, int32_t grid_y, uint16_t team) {
    const std::vector<UnitInfo*> units = Access_GetCellSelectionUnits(grid_x, grid_y, team);
    UnitInfo* result = nullptr;

    if (!units.empty()) {
        const auto position = std::find(units.begin(), units.end(), selected);

        if (position == units.end() || position + 1 == units.end()) {
            result = units.front();

        } else {
            result = *(position + 1);
        }
    }

    return result;
}

/* The team's unit that a click on a cell lands on: the selected unit while the cell's clicks select it, so a click
 * opens its menu before the next one moves on, otherwise the first of the team's units.
 */
UnitInfo* Access_GetCellTeamUnit(UnitInfo* selected, int32_t grid_x, int32_t grid_y, uint16_t team) {
    UnitInfo* result = Access_GetTeamUnit(grid_x, grid_y, team, SELECTABLE);

    if (selected && selected != result && selected->team == team) {
        const std::vector<UnitInfo*> units = Access_GetCellSelectionUnits(grid_x, grid_y, team);

        if (std::find(units.begin(), units.end(), selected) != units.end()) {
            result = selected;
        }
    }

    return result;
}

UnitInfo* Access_GetFirstMiningStation(uint16_t team) {
    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == team && (*it).GetUnitType() == MININGST) {
            return it->Get();
        }
    }

    return nullptr;
}

UnitInfo* Access_GetFirstActiveUnit(uint16_t team, SmartList<UnitInfo>& units) {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).team == team && (*it).GetOrder() != ORDER_IDLE) {
            return it->Get();
        }
    }

    return nullptr;
}

void Access_RenewAttackOrders(SmartList<UnitInfo>& units, uint16_t team) {
    UnitInfo* unit;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        unit = (*it).GetFirstFromUnitList();

        if (unit) {
            if ((*it).team == team && (it->Get() == unit)) {
                Access_GroupAttackOrder(unit, 0);
            }

        } else {
            if ((*it).HasMoveOrder() && (*it).GetOrderState() == ORDER_STATE_EXECUTING_ORDER) {
                if ((*it).team == team && (*it).speed > 0 && (*it).engine == 2) {
                    UnitsManager_SetNewOrder(it->Get(), (*it).GetOrder(), ORDER_STATE_INIT);
                }
            }
        }
    }
}

bool Access_UpdateGroupSpeed(UnitInfo* unit) {
    int32_t max_speed = static_cast<int32_t>(INT32_MAX) - 1L;
    auto units = unit->GetUnitList();

    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        if (((*it).GetOrder() == ORDER_MOVE || (*it).GetOrder() == ORDER_MOVE_TO_ATTACK) &&
            ((*it).GetOrderState() == ORDER_STATE_IN_PROGRESS || (*it).GetOrderState() == ORDER_STATE_IN_TRANSITION ||
             (*it).GetOrderState() == ORDER_STATE_NEW_ORDER)) {
            return false;
        }

        if ((*it).speed < max_speed) {
            max_speed = (*it).speed;
        }
    }

    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        (*it).group_speed = max_speed + 1;
    }

    return true;
}

void Access_GroupAttackOrder(UnitInfo* unit, bool mode) {
    if (Access_UpdateGroupSpeed(unit)) {
        UnitInfo* enemy{nullptr};
        UnitInfo* friendly;

        if (unit->GetOrder() == ORDER_MOVE_TO_ATTACK) {
            enemy = unit->GetEnemy();

            SDL_assert(enemy != nullptr);
        }

        SmartList<UnitInfo>* units = unit->GetUnitList();

        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            friendly = it->Get();

            if ((mode || (friendly->group_speed - 1) != 0) &&
                (friendly->GetOrder() == ORDER_MOVE || friendly->GetOrder() == ORDER_MOVE_TO_ATTACK ||
                 friendly->GetOrder() == ORDER_AWAIT)) {
                if (unit->GetOrder() == ORDER_MOVE_TO_ATTACK) {
                    if (friendly->GetBaseValues()->GetAttribute(ATTRIB_ATTACK) &&
                        Access_IsValidAttackTarget(friendly, enemy)) {
                        friendly->group_speed = 0;
                        friendly->move_to_grid_x = unit->move_to_grid_x;
                        friendly->move_to_grid_y = unit->move_to_grid_y;
                        friendly->SetEnemy(enemy);

                        SDL_assert(friendly->GetBaseValues()->GetAttribute(ATTRIB_SPEED) > 0);

                        UnitsManager_SetNewOrder(friendly, ORDER_MOVE_TO_ATTACK, ORDER_STATE_NEW_ORDER);
                        Paths_RequestPath(friendly, AccessModifier_SameClassBlocks);
                    }

                } else {
                    friendly->move_to_grid_x = friendly->attack_site.x - unit->attack_site.x + unit->move_to_grid_x;
                    friendly->move_to_grid_y = friendly->attack_site.y - unit->attack_site.y + unit->move_to_grid_y;

                    if (friendly->move_to_grid_x < 0) {
                        friendly->move_to_grid_x = 0;

                    } else if (friendly->move_to_grid_x >= ResourceManager_MapSize.x) {
                        friendly->move_to_grid_x = ResourceManager_MapSize.x - 1;
                    }

                    if (friendly->move_to_grid_y < 0) {
                        friendly->move_to_grid_y = 0;

                    } else if (friendly->move_to_grid_y >= ResourceManager_MapSize.y) {
                        friendly->move_to_grid_y = ResourceManager_MapSize.y - 1;
                    }

                    if (friendly->grid_x != friendly->move_to_grid_x || friendly->grid_y != friendly->move_to_grid_y) {
                        friendly->path = nullptr;

                        if (friendly->GetOrder() == ORDER_MOVE_TO_ATTACK) {
                            friendly->SetOrder(ORDER_AWAIT);
                            friendly->SetOrderState(ORDER_STATE_EXECUTING_ORDER);
                        }

                        if (friendly->flags & MOBILE_AIR_UNIT) {
                            UnitsManager_SetNewOrder(friendly, ORDER_MOVE, ORDER_STATE_NEW_ORDER);
                            UnitsManager_PendingAirGroupLeader = friendly;

                        } else if (Paths_RequestPath(friendly, AccessModifier_EnemySameClassBlocks)) {
                            UnitsManager_SetNewOrder(friendly, ORDER_MOVE, ORDER_STATE_NEW_ORDER);
                        }
                    }
                }
            }
        }
    }
}

int32_t Access_GetStoredUnitCount(UnitInfo* unit) {
    SmartList<UnitInfo>* units = nullptr;
    int32_t result = 0;

    if (unit->GetUnitType() == HANGAR) {
        units = &UnitsManager_MobileAirUnits;

    } else {
        units = &UnitsManager_MobileLandSeaUnits;
    }

    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        if ((*it).GetOrder() == ORDER_IDLE && (*it).GetParent() == unit) {
            ++result;
        }
    }

    return result;
}

int32_t Access_GetRepairShopClientCount(uint16_t team, ResourceID unit_type) {
    int32_t result = 0;
    uint32_t flags;
    SmartList<UnitInfo>* units;

    switch (unit_type) {
        case DEPOT: {
            units = &UnitsManager_MobileLandSeaUnits;
            flags = (MOBILE_LAND_UNIT | ELECTRONIC_UNIT);

        } break;

        case HANGAR: {
            units = &UnitsManager_MobileAirUnits;
            flags = (MOBILE_AIR_UNIT | ELECTRONIC_UNIT);
        } break;

        case DOCK: {
            units = &UnitsManager_MobileLandSeaUnits;
            flags = (MOBILE_SEA_UNIT | ELECTRONIC_UNIT);
        } break;

        case BARRACKS: {
            units = &UnitsManager_MobileLandSeaUnits;
            flags = (MOBILE_LAND_UNIT);
        } break;

        default: {
            return 0;
        } break;
    }

    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        const uint32_t unit_flags =
            (*it).flags & (MOBILE_AIR_UNIT | MOBILE_LAND_UNIT | MOBILE_SEA_UNIT | ELECTRONIC_UNIT);

        if ((*it).team == team && (unit_flags == flags) && (*it).hits > 0) {
            ++result;
        }
    }

    return result;
}

bool Access_IsWithinMovementRange(UnitInfo* unit) {
    bool result;

    if (unit->speed) {
        if (unit->path != nullptr) {
            if (unit->path->GetMovementCost(unit) < (unit->speed * 4 + unit->move_fraction)) {
                result = true;
            } else {
                result = false;
            }

        } else {
            result = true;
        }

    } else {
        result = false;
    }

    return result;
}

bool Access_IsValidNextUnit(UnitInfo* unit) {
    SmartPointer<UnitValues> unit_values(unit->GetBaseValues());
    int16_t grid_x = unit->grid_x;
    int16_t grid_y = unit->grid_y;
    bool result;

    if (unit->GetOrder() == ORDER_SENTRY || unit->GetOrder() == ORDER_IDLE || unit->GetOrder() == ORDER_DISABLE ||
        unit->GetOrder() == ORDER_EXPLODE || unit->GetOrderState() == ORDER_STATE_DESTROY ||
        unit->GetOrderState() == ORDER_STATE_READY_TO_EXECUTE_ORDER ||
        (unit->GetOrder() == ORDER_BUILD && unit->GetOrderState() != ORDER_STATE_UNIT_READY)) {
        result = false;

    } else if (Access_IsWithinMovementRange(unit) ||
               (unit->shots > 0 && Access_FindReachableSpot(unit->GetUnitType(), unit, &grid_x, &grid_y,
                                                            unit_values->GetAttribute(ATTRIB_RANGE), 0, 1))) {
        result = true;

    } else {
        result = unit->popup->test(unit);
    }

    return result;
}

UnitInfo* Access_SeekNextUnit(uint16_t team, UnitInfo* unit, bool seek_direction) {
    int32_t list_index;
    int32_t seek_index;
    SmartList<UnitInfo>::Iterator it;
    SmartList<UnitInfo>::Iterator it_end;
    UnitInfo* result;

    list_index = Access_FindUnitInUnitList(unit);

    if (list_index >= 0) {
        it = Access_UnitsLists[list_index]->Find(*unit);
        it_end = Access_UnitsLists[list_index]->End();

    } else if (seek_direction) {
        list_index = 4;

        it = --Access_UnitsLists[list_index]->End();
        it_end = Access_UnitsLists[list_index]->End();

    } else {
        list_index = 0;

        it = Access_UnitsLists[list_index]->Begin();
        it_end = Access_UnitsLists[list_index]->End();
    }

    seek_index = list_index;

    if (seek_direction) {
        do {
            if (it != it_end) {
                ++it;
            }

            do {
                if (it == it_end) {
                    ++seek_index;

                    if (seek_index > 4) {
                        seek_index = 0;
                    }

                    it = Access_UnitsLists[seek_index]->Begin();
                    it_end = Access_UnitsLists[seek_index]->End();
                }
            } while (seek_index != list_index && it == it_end);
        } while (it != it_end && it->Get() != unit && ((*it).team != team || !Access_IsValidNextUnit(it->Get())));

    } else {
        do {
            if (it != it_end) {
                --it;
            }

            do {
                if (it == it_end) {
                    --seek_index;

                    if (seek_index < 0) {
                        seek_index = 4;
                    }

                    it = --Access_UnitsLists[seek_index]->End();
                    it_end = Access_UnitsLists[seek_index]->End();
                }
            } while (seek_index != list_index && it == it_end);
        } while (it != it_end && it->Get() != unit && ((*it).team != team || !Access_IsValidNextUnit(it->Get())));
    }

    if (it != it_end && Access_IsValidNextUnit(it->Get())) {
        result = it->Get();

    } else {
        result = nullptr;
    }

    return result;
}

bool Access_IsHeldByUnit(UnitInfo* unit, SmartList<UnitInfo>* list, SmartList<UnitInfo>::Iterator* it) {
    const auto it_end = list->End();

    for (; *it != it_end; ++*it) {
        if ((*(*it)).GetOrder() == ORDER_IDLE && (*(*it)).GetParent() == unit) {
            break;
        }
    }

    return *it != it_end;
}

UnitInfo* Access_GetActiveUnitWithFlags(int32_t grid_x, int32_t grid_y, uint32_t flags) {
    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        SmartPointer<UnitInfo> unit;
        SmartList<UnitInfo>::Iterator it, it_end;
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            uint32_t units_to_examine = units->GetCount();

            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (it = units->Begin(), it_end = units->End(), unit = *it; it != it_end && units_to_examine > 0;
                 --units_to_examine) {
                if (((*it).flags & flags) && !((*it).flags & GROUND_COVER) && (*it).GetOrder() != ORDER_IDLE) {
                    return it->Get();
                }

                Hash_MapHash.Remove(it->Get());
                Hash_MapHash.Add(it->Get(), true);

                ++it;

                if (it != it_end) {
                    if (*it == unit) {
                        if ((*it).flags & flags) {
                            return it->Get();

                        } else {
                            return nullptr;
                        }

                    } else if (unit->GetUnitType() == LRGTAPE || unit->GetUnitType() == SMLTAPE) {
                        unit = *it;
                    }
                }
            }
        }
    }

    return nullptr;
}

UnitInfo* Access_GetBridge(int32_t grid_x, int32_t grid_y) {
    UnitInfo* unit;

    unit = nullptr;

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).GetUnitType() == BRIDGE) {
                    unit = it->Get();
                    break;
                }
            }
        }
    }

    return unit;
}

UnitInfo* Access_GetUnit2(int32_t grid_x, int32_t grid_y, uint16_t team) {
    UnitInfo* unit;

    unit = nullptr;

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).team == team && ((*it).flags & SELECTABLE) && !((*it).flags & (HOVERING | GROUND_COVER)) &&
                    (*it).GetUnitType() != LANDPAD && (*it).GetOrder() != ORDER_IDLE &&
                    (*it).GetId() != UnitInfo::NO_ID) {
                    unit = it->Get();
                    break;
                }
            }
        }

        if (unit && (unit->GetUnitType() == LRGTAPE || unit->GetUnitType() == SMLTAPE)) {
            unit = unit->GetParent();
        }
    }

    return unit;
}

void Access_DestroyUtilities(int32_t grid_x, int32_t grid_y, bool remove_slabs, bool remove_rubble,
                             bool remove_connectors, bool remove_road) {
    const auto units = Hash_MapHash[Point(grid_x, grid_y)];

    if (units) {
        // the end node must be cached in case Hash_MapHash.Remove() deletes the list
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            switch ((*it).GetUnitType()) {
                case SMLTAPE:
                case LRGTAPE:
                case SMLCONES:
                case LRGCONES: {
                    UnitsManager_DestroyUnit(it->Get());
                } break;

                case ROAD: {
                    if (remove_road) {
                        UnitsManager_DestroyUnit(it->Get());
                    }
                } break;

                case SMLSLAB:
                case LRGSLAB: {
                    if (remove_slabs) {
                        UnitsManager_DestroyUnit(it->Get());
                    }
                } break;

                case CNCT_4W: {
                    if (remove_connectors) {
                        UnitsManager_RemoveConnections(it->Get());
                        UnitsManager_DestroyUnit(it->Get());
                    }
                } break;

                case SMLRUBLE:
                case LRGRUBLE: {
                    if (remove_rubble) {
                        UnitsManager_DestroyUnit(it->Get());
                    }
                } break;
            }
        }
    }
}

void Access_DestroyGroundCovers(UnitInfo* unit) {
    const int16_t unit_grid_x = unit->grid_x;
    const int16_t unit_grid_y = unit->grid_y;
    Point positions[4];
    int32_t cell_count;

    if (unit->flags & BUILDING) {
        cell_count = 4;

        positions[0] = Point(unit_grid_x, unit_grid_y);
        positions[1] = Point(unit_grid_x + 1, unit_grid_y);
        positions[2] = Point(unit_grid_x, unit_grid_y + 1);
        positions[3] = Point(unit_grid_x + 1, unit_grid_y + 1);

    } else {
        cell_count = 1;

        positions[0] = Point(unit_grid_x, unit_grid_y);
    }

    for (int32_t i = 0; i < cell_count; ++i) {
        const auto units = Hash_MapHash[positions[i]];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                // an exploding ground cover is cleared by its own explosion
                if (unit != it->Get() && (*it).GetOrderState() != ORDER_STATE_DESTROY) {
                    switch ((*it).GetUnitType()) {
                        case ROAD:
                        case LANDPAD:
                        case WTRPLTFM:
                        case BRIDGE: {
                            UnitsManager_DestroyUnit(it->Get());
                        } break;
                    }
                }
            }
        }
    }
}

void Access_FindUnitsOnInvalidTerrain(int32_t grid_x, int32_t grid_y, const UnitInfo* destroyed_unit,
                                      SmartList<UnitInfo>* stranded_units) {
    const auto units = Hash_MapHash[Point(grid_x, grid_y)];

    if (units) {
        bool has_landing_pad = false;

        // Check if there's an active landing pad at this position (excluding destroyed units)
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            if ((*it).hits > 0 && it->Get() != destroyed_unit && (*it).GetUnitType() == LANDPAD) {
                has_landing_pad = true;
                break;
            }
        }

        // the end node must be cached in case Hash_MapHash.Remove() deletes the list
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            UnitInfo* const unit = it->Get();

            // Skip the unit being destroyed itself
            if (unit == destroyed_unit) {
                continue;
            }

            // Skip units already destroyed (hits == 0)
            if (unit->hits == 0) {
                continue;
            }

            // Skip terrain-modifying ground cover units (but not mines)
            const ResourceID unit_type = unit->GetUnitType();
            if (unit_type == ROAD || unit_type == BRIDGE || unit_type == WTRPLTFM || unit_type == LANDPAD) {
                continue;
            }

            // Flying aircraft can be over any terrain
            if ((unit->flags & MOBILE_AIR_UNIT) && (unit->flags & HOVERING)) {
                continue;
            }

            // Landed aircraft require a landing pad - stranded if no landing pad present
            if ((unit->flags & MOBILE_AIR_UNIT) && !(unit->flags & HOVERING) && !has_landing_pad) {
                stranded_units->PushBack(*unit);
                continue;
            }

            // Determine the appropriate mode for surface type calculation based on unit type
            const bool mode = (unit->flags & MOBILE_SEA_UNIT) && !(unit->flags & MOBILE_LAND_UNIT);
            const uint8_t surface_type =
                Access_GetModifiedSurfaceTypeExcludingUnit(grid_x, grid_y, destroyed_unit, mode);
            const uint8_t unit_land_type = ResourceManager_GetUnit(unit_type).GetLandType();

            // Check if unit's land type is compatible with surface type
            if (!(unit_land_type & surface_type)) {
                stranded_units->PushBack(*unit);
            }
        }
    }
}

UnitInfo* Access_GetEnemyUnit(uint16_t team, int32_t grid_x, int32_t grid_y, uint32_t flags) {
    UnitInfo* unit;

    unit = nullptr;

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // First try to find an eligible non ground cover unit
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).team != team && ((*it).IsVisibleToTeam(team) || GameManager_MaxSpy) &&
                    (*it).GetOrder() != ORDER_IDLE && ((*it).flags & flags) && (*it).GetOrder() != ORDER_EXPLODE &&
                    (*it).GetOrderState() != ORDER_STATE_DESTROY &&
                    (!((*it).flags & GROUND_COVER) || (*it).GetUnitType() == LANDMINE ||
                     (*it).GetUnitType() == SEAMINE)) {
                    unit = it->Get();
                    break;
                }
            }
        }

        if (!unit && units) {
            // Second try to find a ground cover unit if unit is still nullptr
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).team != team && ((*it).IsVisibleToTeam(team) || GameManager_MaxSpy) &&
                    (*it).GetOrder() != ORDER_IDLE && ((*it).flags & flags) && (*it).GetOrder() != ORDER_EXPLODE &&
                    (*it).GetOrderState() != ORDER_STATE_DESTROY) {
                    unit = it->Get();
                    break;
                }
            }
        }

        if (unit && (unit->GetUnitType() == LRGTAPE || unit->GetUnitType() == SMLTAPE)) {
            unit = unit->GetParent();
        }
    }

    return unit;
}

UnitInfo* Access_GetConstructionUtility(uint16_t team, int32_t grid_x, int32_t grid_y) {
    UnitInfo* unit = nullptr;

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).team == team && (*it).GetUnitType() >= LRGTAPE && (*it).GetUnitType() <= SMLCONES) {
                    unit = it->Get();
                    break;
                }
            }
        }
    }

    return unit;
}

UnitInfo* Access_GetActiveLoader(const UnitInfo* passenger, const UnitInfo* except) {
    /* Only air transports ever hold ORDER_LOAD. */
    for (auto& unit : UnitsManager_MobileAirUnits) {
        if (&unit != except && unit.GetOrder() == ORDER_LOAD && unit.GetParent() == passenger) {
            return &unit;
        }
    }

    return nullptr;
}

UnitInfo* Access_GetTeamUnit(int32_t grid_x, int32_t grid_y, uint16_t team, uint32_t flags) {
    SmartPointer<UnitInfo> unit;

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).team == team && ((*it).flags & flags) && (*it).GetOrder() != ORDER_IDLE &&
                    (*it).GetId() != UnitInfo::NO_ID && (*it).GetUnitType() != LRGTAPE &&
                    (*it).GetUnitType() != SMLTAPE && !((*it).flags & GROUND_COVER)) {
                    unit = *it;
                    break;
                }
            }

            if (!unit) {
                // the end node must be cached in case Hash_MapHash.Remove() deletes the list
                for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                    if ((*it).team == team && ((*it).flags & flags) && (*it).GetOrder() != ORDER_IDLE &&
                        (*it).GetId() != UnitInfo::NO_ID) {
                        unit = *it;
                        break;
                    }
                }
            }
        }

        if (unit && (unit->GetUnitType() == LRGTAPE || unit->GetUnitType() == SMLTAPE)) {
            unit = unit->GetParent();
        }
    }

    return unit.Get();
}

uint32_t Access_GetValidAttackTargetTypes(ResourceID unit_type) {
    uint32_t target_types;

    switch (unit_type) {
        case SCOUT:
        case COMMANDO:
        case INFANTRY:
        case CORVETTE:
        case BATTLSHP:
        case SUBMARNE:
        case MSSLBOAT:
        case BOMBER:
        case JUGGRNT:
        case ALNTANK:
        case ALNASGUN:
        case TANK:
        case ARTILLRY:
        case ROCKTLCH:
        case MISSLLCH:
        case GUNTURRT:
        case ARTYTRRT:
        case ANTIMSSL: {
            target_types = MOBILE_SEA_UNIT | MOBILE_LAND_UNIT | STATIONARY;
        } break;

        case FASTBOAT:
        case FIGHTER:
        case SP_FLAK:
        case ANTIAIR: {
            target_types = MOBILE_AIR_UNIT;
        } break;

        case ALNPLANE: {
            target_types = MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT | STATIONARY;
        } break;

        case LANDMINE:
        case SEAMINE: {
            target_types = MOBILE_SEA_UNIT | MOBILE_LAND_UNIT;
        } break;

        default: {
            target_types = 0;
        } break;
    }

    return target_types;
}

bool Access_IsValidAttackTargetTypeEx(ResourceID attacker, ResourceID target, uint32_t target_flags) {
    switch (target) {
        case BRIDGE:
        case WTRPLTFM:
        case SEAMINE: {
            target_flags = MOBILE_LAND_UNIT;
        } break;

        case SUBMARNE: {
            switch (attacker) {
                case BOMBER:
                case SUBMARNE:
                case CORVETTE:
                case ALNPLANE:
                case SEAMINE: {
                } break;

                default: {
                    return false;
                } break;
            }
        } break;

        case LRGTAPE:
        case SMLTAPE: {
            return false;
        } break;
    }

    return (target_flags & Access_GetValidAttackTargetTypes(attacker)) != 0;
}

bool Access_IsValidAttackTargetEx(ResourceID attacker, ResourceID target, uint32_t target_flags, Point point) {
    uint8_t surface_type;
    bool result;

    surface_type = Access_GetSurfaceType(point.x, point.y);

    if ((attacker == SUBMARNE || attacker == CORVETTE) && (surface_type != SURFACE_TYPE_WATER) &&
        surface_type != SURFACE_TYPE_COAST) {
        result = false;

    } else {
        result = Access_IsValidAttackTargetTypeEx(attacker, target, target_flags);
    }

    return result;
}

bool Access_IsValidAttackTargetType(ResourceID attacker, ResourceID target) {
    return Access_IsValidAttackTargetTypeEx(attacker, target, ResourceManager_GetUnit(target).GetFlags());
}

bool Access_IsValidAttackTarget(ResourceID attacker, ResourceID target, Point point) {
    return Access_IsValidAttackTargetEx(attacker, target, ResourceManager_GetUnit(target).GetFlags(), point);
}

bool Access_IsUnitBusyAtLocation(UnitInfo* unit) {
    bool result;

    result = false;

    const auto units = Hash_MapHash[Point(unit->grid_x, unit->grid_y)];

    if (units) {
        // the end node must be cached in case Hash_MapHash.Remove() deletes the list
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            if (((*it).flags & (MOBILE_SEA_UNIT | MOBILE_LAND_UNIT | STATIONARY)) && !((*it).flags & GROUND_COVER) &&
                (*it).GetOrder() != ORDER_IDLE) {
                result = true;
                break;
            }
        }
    }

    return result;
}

bool Access_IsValidAttackTarget(UnitInfo* attacker, UnitInfo* target, Point point) {
    ResourceID target_type = target->GetUnitType();

    if (target_type == LRGTAPE || target_type == SMLTAPE) {
        target_type = target->GetParent()->GetUnitType();
    }

    return Access_IsValidAttackTarget(attacker->GetUnitType(), attacker->flags, target_type, target->flags, point);
}

// a landed aircraft fires at nothing and is a target for ground fire
bool Access_IsValidAttackTarget(ResourceID attacker_type, uint32_t attacker_flags, ResourceID target_type,
                                uint32_t target_flags, Point point) {
    bool result;

    if (!(attacker_flags & MOBILE_AIR_UNIT) || (attacker_flags & HOVERING)) {
        if ((target_flags & MOBILE_AIR_UNIT) && !(target_flags & HOVERING)) {
            target_flags &= ~MOBILE_AIR_UNIT;
            target_flags |= MOBILE_LAND_UNIT;
        }

        result = Access_IsValidAttackTargetEx(attacker_type, target_type, target_flags, point);

    } else {
        result = false;
    }

    return result;
}

bool Access_IsValidAttackTarget(UnitInfo* attacker, UnitInfo* target) {
    return Access_IsValidAttackTarget(attacker, target, Point(target->grid_x, target->grid_y));
}

UnitInfo* Access_GetAttackTarget(UnitInfo* unit, int32_t grid_x, int32_t grid_y, bool mode) {
    UnitInfo* result{nullptr};
    bool normal_unit{false};

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).team == unit->team) {
                    if (!((*it).flags & MISSILE_UNIT)) {
                        normal_unit = true;
                    }

                } else if (((*it).flags & SELECTABLE) && (*it).GetOrder() != ORDER_EXPLODE &&
                           (*it).GetOrderState() != ORDER_STATE_DESTROY && (*it).GetOrder() != ORDER_IDLE &&
                           Access_IsValidAttackTarget(unit, it->Get(), Point(grid_x, grid_y))) {
                    if (mode) {
                        (*it).SpotByTeam(unit->team);
                    }

                    if ((*it).IsVisibleToTeam(unit->team)) {
                        result = it->Get();
                        break;
                    }
                }
            }
        }

        if (result) {
            if ((result->GetUnitType() == LRGTAPE || result->GetUnitType() == SMLTAPE)) {
                result = result->GetParent();

            } else if (normal_unit && (result->flags & GROUND_COVER)) {
                result = nullptr;
            }
        }
    }

    return result;
}

UnitInfo* Access_GetEnemyMineOnSentry(uint16_t team, int32_t grid_x, int32_t grid_y) {
    UnitInfo* unit;

    unit = nullptr;

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if (((*it).GetUnitType() == LANDMINE || (*it).GetUnitType() == SEAMINE) && (*it).team != team &&
                    (*it).GetOrder() == ORDER_SENTRY) {
                    unit = it->Get();
                    break;
                }
            }
        }
    }

    return unit;
}

void Access_TriggerEnemyMine(uint16_t team, int32_t grid_x, int32_t grid_y) {
    SmartPointer<UnitInfo> mine(Access_GetEnemyMineOnSentry(team, grid_x, grid_y));

    if (mine) {
        mine->SetOrder(ORDER_EXPLODE);
        mine->SetOrderState(ORDER_STATE_EXPLODE);
        mine->SetVisibleToTeam(team, true);

        Ai_UnitSpotted(&*mine, team);
    }
}

UnitInfo* Access_GetAttackTarget2(UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    UnitInfo* result;

    result = nullptr;

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).team != unit->team && !(*it).IsVisibleToTeam(unit->team) && (*it).GetOrder() != ORDER_IDLE &&
                    Access_IsValidAttackTarget(unit, it->Get())) {
                    result = it->Get();
                    break;
                }
            }
        }
    }

    return result;
}

UnitInfo* Access_GetReceiverUnit(UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    UnitInfo* result;
    uint16_t team;
    uint32_t flags;

    result = nullptr;

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        team = unit->team;
        flags = unit->flags;

        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).team == team && (*it).GetOrder() != ORDER_IDLE && Access_CanReceiveUnits(it->Get())) {
                    if (flags & MOBILE_LAND_UNIT) {
                        if (((*it).GetUnitType() == BARRACKS || (*it).GetUnitType() == CLNTRANS ||
                             (*it).GetUnitType() == SEATRANS) &&
                            (unit->GetUnitType() == COMMANDO || unit->GetUnitType() == INFANTRY)) {
                            result = it->Get();
                            break;

                        } else if (((*it).GetUnitType() == DEPOT || (*it).GetUnitType() == SEATRANS) &&
                                   (unit->GetUnitType() != COMMANDO && unit->GetUnitType() != INFANTRY)) {
                            result = it->Get();
                            break;
                        }
                    }

                    if ((flags & (MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) == MOBILE_SEA_UNIT) {
                        if ((*it).GetUnitType() == DOCK) {
                            result = it->Get();
                            break;
                        }
                    }

                    if (flags & MOBILE_AIR_UNIT) {
                        if ((*it).GetUnitType() == LANDPAD || (*it).GetUnitType() == HANGAR) {
                            result = it->Get();
                            break;
                        }
                    }
                }
            }
        }
    }

    return result;
}

bool Access_CanReceiveUnits(const UnitInfo* receiver) {
    // a destroyed or exploding unit takes nothing in, what it holds is destroyed with it
    return receiver->hits > 0 && receiver->GetOrderState() != ORDER_STATE_DESTROY;
}

UnitInfo* Access_GetTeamBuilding(uint16_t team, int32_t grid_x, int32_t grid_y) {
    UnitInfo* unit{nullptr};

    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const auto units = Hash_MapHash[Point(grid_x, grid_y)];

        if (units) {
            // the end node must be cached in case Hash_MapHash.Remove() deletes the list
            for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                if ((*it).team == team && (*it).GetOrder() != ORDER_IDLE && (*it).IsComplexMember()) {
                    unit = it->Get();
                    break;
                }
            }
        }
    }

    return unit;
}

void Access_MultiSelect(UnitInfo* unit, Rect* bounds) {
    Rect selection;
    UnitInfo* parent = nullptr;
    int32_t unit_count;
    bool limit_reached;

    selection.ulx = (bounds->ulx + 16) / 64;
    selection.uly = (bounds->uly + 16) / 64;
    selection.lrx = (bounds->lrx - 16) / 64;
    selection.lry = (bounds->lry - 16) / 64;

    if (unit) {
        if (unit->team == GameManager_PlayerTeam &&
            (unit->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) &&
            unit->GetOrderState() == ORDER_STATE_EXECUTING_ORDER && unit->grid_x >= selection.ulx &&
            unit->grid_x <= selection.lrx && unit->grid_y >= selection.uly && unit->grid_y <= selection.lry &&
            !(unit->GetOrder() == ORDER_DISABLE ||
              (unit->GetOrder() == ORDER_IDLE && unit->GetPriorOrder() == ORDER_DISABLE))) {
            parent = unit;
            unit->ClearUnitList();
            unit->AllocateUnitList();
        }
    }

    if (parent) {
        unit_count = 1;

    } else {
        unit_count = 0;
    }

    limit_reached = false;

    for (int32_t y = selection.uly; y <= selection.lry && !limit_reached; ++y) {
        for (int32_t x = selection.ulx; x <= selection.lrx && !limit_reached; ++x) {
            UnitInfo* unit2 =
                Access_GetTeamUnit(x, y, GameManager_PlayerTeam, MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT);

            if (unit2 &&
                (unit2->GetOrderState() == ORDER_STATE_EXECUTING_ORDER ||
                 unit2->GetOrderState() == ORDER_STATE_READY_TO_EXECUTE_ORDER) &&
                !(unit2->GetOrder() == ORDER_DISABLE ||
                  (unit2->GetOrder() == ORDER_IDLE && unit2->GetPriorOrder() == ORDER_DISABLE))) {
                unit2->ClearUnitList();

                if (!parent) {
                    unit2->AllocateUnitList();
                    parent = unit2;
                    ++unit_count;
                }

                unit2->AssignUnitList(parent);

                if (parent != unit2) {
                    ++unit_count;
                }

                if (unit_count >= 10) {
                    limit_reached = true;
                }
            }
        }
    }

    if (unit_count > 0) {
        if (unit_count == 1) {
            parent->ClearUnitList();

        } else {
            Access_UpdateMultiSelection(parent);
        }

        if (parent != unit) {
            GameManager_MenuUnitSelect(parent);
        }
    }
}

void Access_ProcessGroupAirPath(UnitInfo* unit) {
    unit->path = Paths_GetAirPath(unit);

    if (unit->path != nullptr) {
        if (Remote_IsNetworkGame) {
            Remote_SendNetPacket_38(unit);
        }

    } else {
        unit->BlockedOnPathRequest(false);

        unit->ClearUnitList();
    }
}

bool Access_AreTaskEventsPending() {
    for (int32_t i = std::size(Access_UnitsLists) - 1; i >= 0; --i) {
        for (auto it = Access_UnitsLists[i]->Begin(), it_end = Access_UnitsLists[i]->End(); it != it_end; ++it) {
            if ((*it).GetOrder() == ORDER_FIRE || (*it).GetOrder() == ORDER_EXPLODE ||
                (*it).GetOrder() == ORDER_ACTIVATE || (*it).GetOrder() == ORDER_AWAIT_TAPE_POSITIONING ||
                (*it).GetOrder() == ORDER_AWAIT_DISABLE_UNIT || (*it).GetOrder() == ORDER_AWAIT_STEAL_UNIT ||
                (*it).GetOrder() == ORDER_AWAIT_SCALING || (*it).GetOrderState() == ORDER_STATE_DESTROY ||
                ((*it).GetOrder() == ORDER_MOVE && (*it).GetOrderState() != ORDER_STATE_EXECUTING_ORDER) ||
                ((*it).GetOrder() == ORDER_MOVE_TO_UNIT && (*it).GetOrderState() != ORDER_STATE_EXECUTING_ORDER) ||
                ((*it).GetOrder() == ORDER_MOVE_TO_ATTACK && (*it).GetOrderState() != ORDER_STATE_EXECUTING_ORDER) ||
                (*it).GetOrderState() == ORDER_STATE_INIT) {
                if ((*it).GetOrderState() == ORDER_STATE_NEW_ORDER && (*it).team == GameManager_PlayerTeam &&
                    !ResourceManager_GetPathsManager().HasRequest(it->Get())) {
                    if ((*it).path != nullptr) {
                        if ((*it).GetFirstFromUnitList()) {
                            Access_ProcessNewGroupOrder(it->Get());

                        } else {
                            (*it).SetOrderState(ORDER_STATE_ISSUING_PATH);

                            if (Remote_IsNetworkGame) {
                                Remote_SendNetPacket_08(it->Get());
                            }
                        }

                    } else if (((*it).flags & MOBILE_AIR_UNIT) && (*it).GetOrder() != ORDER_MOVE_TO_ATTACK) {
                        Access_ProcessGroupAirPath(it->Get());

                    } else {
                        Paths_RequestPath(it->Get(), AccessModifier_SameClassBlocks);
                    }
                }

                return true;
            }
        }
    }

    for (uint32_t i = 0; i < std::size(UnitsManager_DelayedAttackTargets); ++i) {
        if (UnitsManager_DelayedAttackTargets[i].GetCount()) {
            return true;
        }
    }

    if (Remote_IsNetworkGame) {
        Remote_WaitEndTurnAcknowledge();
    }

    return false;
}

bool Access_ProcessNewGroupOrder(UnitInfo* unit) {
    bool result;

    if (unit) {
        SmartList<UnitInfo>* group;

        group = unit->GetUnitList();

        if (group) {
            for (auto it = group->Begin(), it_end = group->End(); it != it_end; ++it) {
                if ((*it).GetOrderState() == ORDER_STATE_NEW_ORDER && (*it).path == nullptr) {
                    if ((*it).hits > 0) {
                        if (((*it).flags & MOBILE_AIR_UNIT) && (*it).GetOrder() != ORDER_MOVE_TO_ATTACK) {
                            Access_ProcessGroupAirPath(it->Get());
                        }

                        return false;

                    } else {
                        (*it).ClearUnitList();
                    }
                }
            }

            for (auto it = group->Begin(), it_end = group->End(); it != it_end; ++it) {
                unit = it->Get();

                if (unit->GetOrderState() == ORDER_STATE_NEW_ORDER) {
                    unit->SetOrderState(ORDER_STATE_ISSUING_PATH);

                    if (Remote_IsNetworkGame) {
                        Remote_SendNetPacket_08(unit);
                    }
                }
            }

            result = true;

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void Access_UpdateMultiSelection(UnitInfo* unit) {
    SmartList<UnitInfo>* units;

    unit->MoveToFrontInUnitList();
    units = unit->GetUnitList();

    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        (*it).SetOrder(ORDER_AWAIT);
        (*it).move_to_grid_x = (*it).grid_x;
        (*it).move_to_grid_y = (*it).grid_y;
        (*it).attack_site.x = (*it).grid_x;
        (*it).attack_site.y = (*it).grid_y;
        (*it).path = nullptr;

        if (Remote_IsNetworkGame) {
            Remote_SendNetPacket_38(it->Get());
        }
    }
}

bool Access_IsGroupOrderInterrupted(UnitInfo* unit) {
    SmartList<UnitInfo>* units;

    units = unit->GetUnitList();

    if (units) {
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            if (((*it).GetOrder() == ORDER_MOVE || (*it).GetOrder() == ORDER_MOVE_TO_ATTACK) &&
                ((*it).GetOrderState() == ORDER_STATE_IN_PROGRESS ||
                 (*it).GetOrderState() == ORDER_STATE_IN_TRANSITION ||
                 (*it).GetOrderState() == ORDER_STATE_NEW_ORDER)) {
                return true;
            }
        }
    }

    return false;
}

bool Access_IsInsideBounds(Rect* bounds, Point* point) {
    return point->x >= bounds->ulx && point->x < bounds->lrx && point->y >= bounds->uly && point->y < bounds->lry;
}
