/* Copyright (c) 2021 M.A.X. Port Team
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

#ifndef UNITS_MANAGER_HPP
#define UNITS_MANAGER_HPP

#include "ctinfo.hpp"
#include "order_gate.hpp"
#include "teammissionsupplies.hpp"
#include "teamunits.hpp"
#include "unitinfo.hpp"

struct MessageUnit;

struct PopupFunctions {
    void (*init)(UnitInfo* unit, struct PopupButtons* buttons);
    bool (*test)(UnitInfo* unit);
};

extern uint16_t UnitsManager_DelayedReactionsTeam;

extern uint32_t UnitsManager_DelayedReactionsSyncCounter;

extern uint32_t UnitsManager_UnitIdCounter;

extern SmartList<UnitInfo> UnitsManager_GroundCoverUnits;
extern SmartList<UnitInfo> UnitsManager_MobileLandSeaUnits;
extern SmartList<UnitInfo> UnitsManager_ParticleUnits;
extern SmartList<UnitInfo> UnitsManager_StationaryUnits;
extern SmartList<UnitInfo> UnitsManager_MobileAirUnits;
extern SmartList<UnitInfo> UnitsManager_PendingAttacks;

extern const char* const UnitsManager_Orders[];

extern SmartPointer<UnitInfo> UnitsManager_PendingAirGroupLeader;

extern SmartList<UnitInfo> UnitsManager_DelayedAttackTargets[PLAYER_TEAM_MAX];

extern bool UnitsManager_OrdersPending;
extern bool UnitsManager_CombatEffectsActive;
extern bool UnitsManager_DelayedReactionsPending;

extern int8_t UnitsManager_BobEffectQuota;
extern bool UnitsManager_ResetBobState;

extern CTInfo UnitsManager_TeamInfo[PLAYER_TEAM_MAX];

extern struct PopupFunctions UnitsManager_PopupCallbacks[];

extern TeamMissionSupplies UnitsManager_TeamMissionSupplies[PLAYER_TEAM_MAX];

void UnitsManager_PerformAction(UnitInfo* unit);
int32_t UnitsManager_CalculateAttackDamage(UnitInfo* attacker_unit, UnitInfo* target_unit, int32_t damage_potential);
UnitValues* UnitsManager_GetCurrentUnitValues(CTInfo* team_info, ResourceID unit_type);

/* What a message says about the next unit of a type that a team builds.
 */
MessageUnit UnitsManager_GetNextUnit(uint16_t team, ResourceID unit_type);

bool UnitsManager_IsMasterBuilderPlaceable(UnitInfo* unit, int32_t grid_x, int32_t grid_y);
void UnitsManager_InitPopupMenus();

/* Fills the popup with the buttons of what the unit takes: a held unit takes only its self destruct.
 */
void UnitsManager_InitPopup(UnitInfo* unit, struct PopupButtons* buttons);

void UnitsManager_InitDelayedReactionsTeam();
int32_t UnitsManager_GetStealthChancePercentage(UnitInfo* unit1, UnitInfo* unit2, int32_t order);
int32_t UnitsManager_GetStealthChancePercentage(UnitInfo* unit1, UnitValues* values, int32_t order);
bool UnitsManager_IsValidStealthTarget(UnitInfo* unit, UnitInfo* target, int32_t order);
bool UnitsManager_IsOfferedPartner(UnitInfo* unit, UnitInfo* partner, int32_t order);
bool UnitsManager_IsValidPartner(UnitInfo* unit, UnitInfo* partner, int32_t order);
bool UnitsManager_IsEngaged(UnitInfo* unit);
bool UnitsManager_IsWaitingPassenger(const UnitInfo* loader, const UnitInfo* passenger);
bool UnitsManager_CanLiftPassenger(const UnitInfo* transporter, const UnitInfo* passenger);
bool UnitsManager_IsLoweringUnit(UnitInfo* unit);
void UnitsManager_EndAttack(UnitInfo* unit);
SmartPointer<UnitInfo> UnitsManager_SpawnUnit(ResourceID unit_type, uint16_t team, int32_t grid_x, int32_t grid_y,
                                              UnitInfo* parent);
void UnitsManager_ProcessOrders();
void UnitsManager_ProcessEconomyOrders(uint16_t team);

/* A hit that the unit survives shows its effect at once, and the unit's orders go on.
 */
void UnitsManager_StartHitEffect(UnitInfo* unit);

/* Asks the unit for an order with its partners and cells, as a request of its kind, and gives whether the unit takes
 * it. A request that the order gate refuses changes nothing. The unit decides from its current order whether the new
 * order goes on top, takes the current one's place or waits for the end of the step that the unit is taking.
 */
bool UnitsManager_SetNewOrderInt(UnitInfo* unit, const OrderRequest request, const UnitOrderType order,
                                 const UnitOrderStateType state, const UnitInfo::OrderContext& context = {});

/* Asks the unit for an order as UnitsManager_SetNewOrderInt() does, and reports a taken order to the network peers.
 */
bool UnitsManager_SetNewOrder(UnitInfo* unit, const OrderRequest request, const UnitOrderType order,
                              const UnitOrderStateType state, const UnitInfo::OrderContext& context = {});

/* Whether the order works on the unit's parent: the container or the site that the unit waits in, its finished unit,
 * or the partner of a sequence that tests the parent when it resolves.
 */
bool UnitsManager_IsParentOrder(UnitOrderType order);

void UnitsManager_MoveUnit(UnitInfo* unit, int32_t grid_x, int32_t grid_y);
uint32_t UnitsManager_MoveUnitAndParent(UnitInfo* unit, int32_t grid_x, int32_t grid_y);
void UnitsManager_SetInitialMining(UnitInfo* unit, int32_t grid_x, int32_t grid_y);
void UnitsManager_StartBuild(UnitInfo* unit);
bool UnitsManager_IsUnitUnderWater(UnitInfo* unit);
bool UnitsManager_IsUnitUnderWater(ResourceID unit_type, Point position);

/* The mine type that a unit of the type lays and picks up, INVALID_ID for a unit type that lays no mines.
 */
ResourceID UnitsManager_GetMineType(ResourceID unit_type);

/* The first unit type that lays and picks up mines of the type, INVALID_ID for a type that no unit type lays.
 */
ResourceID UnitsManager_GetMineLayerType(ResourceID mine_type);

void UnitsManager_UpdateConnectors(UnitInfo* unit);

/* Removes the connectors that lie beneath a building, as some missions start with a few of them. The building has the
 * same links, so those of the neighbors stay.
 */
void UnitsManager_RemoveCoveredConnectors();

/* Takes back the links of buildings to neighbors that are not there, as one mission starts with such a link.
 */
void UnitsManager_RemoveDeadConnections();

void UnitsManager_RecountBuiltStatistics();
bool UnitsManager_IsLiving(const UnitInfo* unit);
void UnitsManager_LetGo(UnitInfo* unit);
void UnitsManager_LandMissile(UnitInfo* missile);
void UnitsManager_DestroyUnit(UnitInfo* unit, bool count_casualty = false);
SmartPointer<UnitInfo> UnitsManager_DeployUnit(ResourceID unit_type, uint16_t team, Complex* complex, int32_t grid_x,
                                               int32_t grid_y, uint8_t unit_angle, bool is_existing_unit = false,
                                               bool skip_map_status_update = false);
void UnitsManager_RemoveConnections(UnitInfo* unit);
int32_t UnitsManager_GetTargetAngle(int32_t distance_x, int32_t distance_y);
int32_t UnitsManager_GetFiringAngle(int32_t distance_x, int32_t distance_y);
void UnitsManager_AddToDelayedReactionList(UnitInfo* unit);
void UnitsManager_ScaleUnit(UnitInfo* unit, const OrderRequest request, const UnitOrderStateType state);
void UnitsManager_RemoveUnitFromUnitLists(UnitInfo* unit);
int32_t UnitsManager_GetAttackDamage(UnitInfo* attacker, UnitInfo* target, int32_t attack_potential);
int32_t UnitsManager_GetAttackDamage(UnitInfo* attacker, ResourceID target_type, UnitValues* target_values,
                                     int32_t attack_potential);

/* The damage of an attacker of the type and values to a target of the type and values.
 */
int32_t UnitsManager_GetAttackDamage(ResourceID attacker_type, UnitValues* attacker_values, ResourceID target_type,
                                     UnitValues* target_values, int32_t attack_potential);

bool UnitsManager_IsWithinAttackRange(UnitInfo* unit, UnitInfo* target);
int32_t UnitsManager_GetReactionDamage(UnitInfo* reactor, UnitInfo* target);
bool UnitsManager_IsAccessible(uint16_t team, ResourceID unit_type, int32_t grid_x, int32_t grid_y, uint32_t flags);
bool UnitsManager_IsAircraftReadyToLeave(const UnitInfo* unit);
bool UnitsManager_IsReadyToLeave(const UnitInfo* unit);
bool UnitsManager_IsBuildSiteAccessible(UnitInfo* builder, ResourceID unit_type, int32_t grid_x, int32_t grid_y,
                                        uint32_t flags);
bool UnitsManager_IssueBuildOrder(UnitInfo* unit, int16_t* grid_x, int16_t* grid_y, ResourceID unit_type);
bool UnitsManager_LoadUnit(UnitInfo* unit);

#endif /* UNITS_MANAGER_HPP */
