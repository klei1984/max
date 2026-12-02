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

#ifndef AI_PLAYER_HPP
#define AI_PLAYER_HPP

#include <vector>

#include "base_circles.hpp"
#include "spottedunit.hpp"
#include "taskattackreserve.hpp"
#include "taskclearzone.hpp"
#include "taskpathrequest.hpp"
#include "terraindistancefield.hpp"
#include "threatmap.hpp"
#include "threatmodel.hpp"
#include "transportorder.hpp"
#include "unitinfo.hpp"
#include "weighttable.hpp"

class AccessMap;

struct BuildOrder {
    uint8_t primary_attribute;
    ResourceID unit_type;

    BuildOrder() : primary_attribute(0), unit_type(INVALID_ID) {}
    BuildOrder(uint8_t primary_attribute, ResourceID unit_type)
        : primary_attribute(primary_attribute), unit_type(unit_type) {}
};

class AiPlayer {
    // attacks at the same time: at least the minimum, one per AttackValue of military value, at most the maximum
    static constexpr int32_t AttackTaskLimitMin{3};
    static constexpr int32_t AttackTaskLimitMax{8};
    static constexpr int32_t AttackValue{600};

    uint16_t player_team;
    uint8_t strategy;
    int16_t greenhouse_ratio;
    int16_t minefield_density;
    BuildOrder build_order;
    int16_t upgrade_cost;
    bool need_init;
    bool tasks_pending;
    uint8_t end_turn_retry_counter;

    SmartPointer<TaskClearZone> task_clear_ground_zone;
    SmartPointer<TaskClearZone> task_clear_air_zone;

    SmartList<Task> task_list;

    SmartPointer<Task> check_assaults_task;
    SmartPointer<Task> defense_reserve_task;
    SmartPointer<Task> find_mines_task;
    SmartPointer<Task> place_mines_task;
    SmartPointer<TaskAttackReserve> attack_reserve_task;
    // ranked from the most to the least urgent, sized at each turn start
    std::vector<SmartPointer<Task>> attack_tasks;
    // the military value one attack may draw, set at each turn start
    int32_t attack_value_share{AttackValue};

    SmartList<SpottedUnit> spotted_units;
    uint32_t records_epoch{0};
    ThreatModel threat_model;

    std::vector<BaseCircle> own_bases;
    std::vector<BaseCircle> enemy_bases;
    uint32_t base_circles_version{0};

    SmartList<UnitInfo> air_force;
    SmartList<UnitInfo> ground_forces;

    int16_t dimension_x;

    uint8_t** info_map;
    int8_t** mine_map;

    SmartList<TransportOrder> transport_orders;

    Point target_location;

    WeightTable weight_table_ground_defense;
    WeightTable weight_table_scout;
    WeightTable weight_table_tanks;
    WeightTable weight_table_assault_guns;
    WeightTable weight_table_missile_launcher;
    WeightTable weight_table_air_defense;
    WeightTable weight_table_aircrafts;
    WeightTable weight_table_bomber;
    WeightTable weight_table_9;
    WeightTable weight_table_fastboat;
    WeightTable weight_table_corvette;
    WeightTable weight_table_submarine;
    WeightTable weight_table_battleships;
    WeightTable weight_table_missileboat;
    WeightTable weight_table_support_ships;
    WeightTable weight_table_commando;
    WeightTable weight_table_infantry;
    WeightTable weight_table_generic;

    void AddBuilding(UnitInfo* unit);
    void RebuildWeightTable(WeightTable& table, ResourceID unit_type, int32_t factor);
    void RebuildWeightTables(ResourceID unit_type, int32_t factor);
    void UpdateWeightTables();
    static void MoveFinishedCallback(Task* task, UnitInfo* unit, char result);
    Point GetUnitClusterCoordinates(uint16_t team, SmartList<UnitInfo>* units);
    Point GetTeamClusterCoordinates(uint16_t team);
    void UpdatePriorityTasks();
    bool IsSpottedUnitDisproved(SpottedUnit& spotted_unit) const;
    void ForgetSpottedUnits();
    void UpdateBaseCircles();
    int32_t GetMilitaryValue() const;
    void DetermineTargetLocation(Point position);
    bool IsKeyFacility(ResourceID unit_type);
    void DetermineResearchProjects();
    bool IsPotentialSpotter(uint16_t team, UnitInfo* unit);
    void UpdateAccessMap(Point point1, Point point2, AccessMap& access_map);
    bool CheckAttacks();
    void RegisterReadyAndAbleUnits(SmartList<UnitInfo>* units);
    bool AreActionsPending();
    bool IsDemoMode();
    void RegisterIdleUnits();
    static int32_t GetTotalProjectedDamage(const SpottedUnit& target, int32_t caution_level, uint16_t team,
                                           SmartList<UnitInfo>* units);
    // what a threat map counts of one source of fire
    struct ThreatSource {
        ResourceID unit_type;
        uint32_t unit_flags;
        UnitValues* values;
        int32_t shots;
        int32_t ammo;
        int32_t speed;
        Point position;
        int32_t widening;
    };

    static void UpdateMap(int16_t** map, Point position, int32_t range, int32_t damage_potential, bool normalize);
    static void UpdateThreatMaps(ThreatMap* threat_map, ResourceID unit_type, Point position, int32_t range,
                                 int32_t attack, int32_t shots, int32_t& ammo, bool normalize);
    void InvalidateThreatMaps();
    static void DetermineDefenses(SmartList<UnitInfo>* units, int16_t** map);
    static void DetermineThreats(const ThreatSource& source, int32_t caution_level, ThreatMap* air_force_map,
                                 ThreatMap* ground_forces_map);
    static void SumUpMaps(int16_t** map1, int16_t** map2);
    static void NormalizeThreatMap(ThreatMap* threat_map);
    static bool IsAbleToAttack(UnitInfo* attacker, ResourceID target_type, uint16_t team);
    static bool IsAbleToAttack(const SpottedUnit& attacker, ResourceID target_type);
    bool IsAreaExplained(const SpottedUnit& area) const;
    void ChangeRecords();
    bool UpdateThreatModel();
    int32_t QueryThreatModel(UnitInfo* unit, Point site, int32_t caution_level) const;
    void SetMineMapEntry(int32_t grid_x, int32_t grid_y, int8_t value);
    ThreatMap* GetThreatMap(int32_t risk_level, int32_t caution_level);
    void BuildThreatMap(ThreatMap* threat_map, int32_t risk_level, int32_t caution_level, bool apply_mask);
    void MaskByTeamVisibility(ThreatMap* threat_map, int32_t risk_level);
    WeightTable GetWeightTable(ResourceID unit_type);
    void AddThreatToMineMap(int32_t grid_x, int32_t grid_y, int32_t range, int32_t damage_potential, int32_t factor);
    void MineSpotted(UnitInfo* unit);
    static bool IsSurfaceTypePresent(Point site, int32_t range, int32_t surface_type);
    int32_t SelectTeamClan();
    void RollGreenhouseRatio();
    void RollMinefieldDensity();
    bool AddUnitToTeamMissionSupplies(ResourceID unit_type, uint16_t supplies);
    static int32_t GetVictoryConditionsFactor();
    void RollTeamMissionSupplies(int32_t clan);
    static void AddBuildOrder(SmartObjectArray<BuildOrder>* build_orders, uint16_t team, ResourceID unit_type,
                              int32_t attribute);
    void CheckReconnaissanceNeeds(SmartObjectArray<BuildOrder>* build_orders, ResourceID unit_type, bool mode);
    int32_t GetMaxSpottedScan(ResourceID unit_type);
    SmartObjectArray<BuildOrder> ChooseStrategicBuildOrders(bool mode);
    void ProcessBuildOrders(SmartObjectArray<BuildOrder> build_orders);
    SmartObjectArray<BuildOrder> ChooseGenericBuildOrders();
    void ChooseInitialUpgrades(int32_t team_gold);
    void UpgradeUnitType();

public:
    AiPlayer();
    ~AiPlayer();

    int32_t GetStrategy() const;
    uint8_t** GetInfoMap();
    Point GetTargetLocation() const;
    uint16_t GetGreenhouseRatio() const;
    int8_t** GetMineMap();
    void AddTransportOrder(TransportOrder* transport_order);
    Task* FindManager(Point site);
    SmartList<SpottedUnit>& GetSpottedUnits();
    const std::vector<BaseCircle>& GetOwnBases() const;
    const std::vector<BaseCircle>& GetEnemyBases() const;
    uint32_t GetBaseCirclesVersion() const;
    int32_t GetAttackValueShare() const;
    void DetermineAttack(SpottedUnit* spotted_unit, uint16_t task_priority);
    void AddMilitaryUnit(UnitInfo* unit);
    bool IsEnemyTeam(const uint8_t team) const;
    void BeginTurn();
    void GuessEnemyAttackDirections();
    void PlanMinefields();
    void ChangeTasksPendingFlag(bool value);
    bool CheckEndTurn();
    void LogEndTurnState() const;
    bool CreateBuilding(ResourceID unit_type, Point position, Task* task);
    void Init(uint16_t team);
    int32_t GetPredictedAttack(const SpottedUnit& target, int32_t caution_level);
    int16_t** GetDamagePotentialMap(UnitInfo* unit, int32_t caution_level);
    int16_t** GetDamagePotentialMap(ResourceID unit_type, int32_t caution_level);
    int32_t GetDamagePotential(UnitInfo* unit, Point site, int32_t caution_level);
    int32_t GetCachedDamagePotential(UnitInfo* unit, Point site, int32_t caution_level) const;
    int32_t GetUnmaskedDamagePotential(UnitInfo* unit, Point site, int32_t caution_level);
    int32_t GetModelDamagePotential(UnitInfo* unit, Point site, int32_t caution_level) const;

    /* Whether the team thinks an enemy sees the unit on the site. Among equally safe stops, the unseen ones come first.
     */
    bool IsInEnemySight(UnitInfo* unit, Point site);

    void ClearZone(Zone* zone);
    void WithdrawZone(Zone* zone);
    WeightTable GetFilteredWeightTable(ResourceID unit_type, uint16_t flags);
    void SetInfoMapPoint(Point site);
    void UpdateMineMap(Point site);
    void MarkMineMapPoint(Point site);
    int8_t GetMineMapEntry(Point site);

    /* Whether a walk may pass the site without stopping on it: fire hits a unit where its move ends, a mine as it
     * enters the site.
     */
    bool IsPassable(const int16_t* const* damage_potential_map, int32_t unit_hits, Point site);

    /* The index of the first of the cells from which the unit sees the last position of a recorded enemy out of sight
     * that can attack it, where the unit halts on enemy sight; -1 when there is none.
     */
    int32_t FindRevealCell(UnitInfo* unit, const std::vector<Point>& cells);

    void FindMines(UnitInfo* unit);
    WeightTable GetExtendedWeightTable(const SpottedUnit& target, uint8_t flags);
    bool ShouldUpgradeUnit(UnitInfo* unit);
    void RemoveUnit(UnitInfo* unit);
    SpottedUnit* FindSpottedUnit(UnitInfo* unit);
    void UnitSpotted(UnitInfo* unit);
    void UnitHidden(UnitInfo* unit);
    void AttackerUnseen(UnitInfo* attacker, Point site);
    bool MatchPath(TaskPathRequest* request);
    bool SelectStrategy();
    void FileSave(SmartFileWriter& file);
    void FileLoad(SmartFileReader& file);
    void ChooseUpgrade(SmartObjectArray<BuildOrder> build_orders1, SmartObjectArray<BuildOrder> build_orders2);
};

void AiPlayer_UpgradeStationaryUnit(UnitInfo* unit);
int32_t AiPlayer_CalculateProjectedDamage(UnitInfo* friendly_unit, const SpottedUnit& target, int32_t caution_level);
int32_t AiPlayer_GetProjectedDamage(UnitInfo* friendly_unit, const SpottedUnit& target, int32_t caution_level);

extern AiPlayer AiPlayer_Teams[PLAYER_TEAM_MAX - 1];
extern std::unique_ptr<TerrainDistanceField> AiPlayer_TerrainDistanceField;

#endif /* AI_PLAYER_HPP */
