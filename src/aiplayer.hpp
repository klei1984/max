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

#include <memory>
#include <vector>

#include "base_circles.hpp"
#include "killzonemap.hpp"
#include "reachmap.hpp"
#include "spottedunit.hpp"
#include "taskattackreserve.hpp"
#include "taskclearzone.hpp"
#include "taskpathrequest.hpp"
#include "terraindistancefield.hpp"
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
    // attacks of each kind at the same time: at least the minimum, one per AttackValue of military value, at most the
    // maximum
    static constexpr int32_t AttackTaskLimitMin{3};
    static constexpr int32_t AttackTaskLimitMax{8};
    static constexpr int32_t AttackValue{600};

    /* While the search runs, a cell not seen for this many turns counts as not searched, and a lost contact older than
     * this is given up.
     */
    static constexpr int32_t SearchMemoryTurns{20};
    static constexpr int32_t LostContactRadius{10};
    static constexpr size_t LostContactLimit{8};

    // the gold is kept for a scan upgrade only while the gold and this many turns of income pay for it
    static constexpr int32_t ScanSavingTurns{5};

    // the turns for which the team leaves out rubble or a mine after a trip there was blocked
    static constexpr int32_t BlockedClearingTurns{5};

    /* The last-seen cell of an enemy whose record the team forgot, and the surfaces around it not seen since.
     */
    struct LostContact {
        Point position;
        uint16_t team;
        int32_t turn;
        uint32_t open_surfaces;
    };

    /* The place of rubble or a mine that a trip to clear it did not get to, and the turn of the trip.
     */
    struct BlockedClearing {
        Point site;
        int32_t turn;
    };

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
    // the places for attacks on threats near the team's buildings, and as many for the other attacks, set at each turn
    // start
    int32_t attack_limit{AttackTaskLimitMin};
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

    /* The search for enemy teams in play of which the team holds no record. Not saved: after a load the explored cells
     * count as seen in the turn of the load.
     */
    std::vector<int32_t> sight_turns;
    std::vector<LostContact> lost_contacts;
    uint32_t searched_teams{0};

    KillZoneMap kill_zones;

    // the cells that the team's builders get to, a map per builder type, made when the turn first asks for it
    std::vector<std::unique_ptr<ReachMap>> reach_maps;

    // the groups of cells that units get between on their own way, a map per type, made when the turn first asks for it
    std::vector<std::unique_ptr<WayMap>> way_maps;

    // rubble and mines that a trip to clear them did not get to a short time ago
    std::vector<BlockedClearing> blocked_clearings;

    // the type that builds each unit type by the game rules, asked once at the start of a game
    std::vector<ResourceID> builder_types;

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
    void UpdateAttackLimits();
    bool IsSpottedUnitDisproved(SpottedUnit& spotted_unit) const;
    void ForgetSpottedUnits();
    void ForgetBlockedClearings();
    void InitSearch();
    void UpdateSearch();
    void AddLostContact(const SpottedUnit& record);
    uint32_t GetOpenSurfaces(const LostContact& contact) const;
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
    void RegisterIdleUnits();
    static int32_t GetTotalProjectedDamage(const SpottedUnit& target, int32_t caution_level, uint16_t team,
                                           SmartList<UnitInfo>* units);
    static bool IsAbleToAttack(const SpottedUnit& attacker, ResourceID target_type);
    bool IsAreaExplained(const SpottedUnit& area) const;
    void ChangeRecords();
    bool UpdateThreatModel();
    int32_t QueryThreatModel(UnitInfo* unit, Point site, int32_t caution_level) const;
    void SetMineMapEntry(int32_t grid_x, int32_t grid_y, int8_t value);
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
    SmartObjectArray<BuildOrder> ChooseScanBuildOrders();
    void ProcessBuildOrders(SmartObjectArray<BuildOrder> build_orders, bool with_mobile_units);
    SmartObjectArray<BuildOrder> ChooseGenericBuildOrders();
    void ChooseInitialUpgrades(int32_t team_gold);
    void UpgradeUnitType();
    void BuyUpgrade();
    void BuyUpgrades();

    /* The gold the team's working refineries add in a turn.
     */
    int32_t GetGoldIncome() const;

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
    void DetermineAttack(SpottedUnit* spotted_unit, uint16_t task_priority, bool is_sweep = false);
    void AddMilitaryUnit(UnitInfo* unit);
    bool IsEnemyTeam(const uint8_t team) const;
    void BeginTurn();
    void GuessEnemyAttackDirections();
    void PlanMinefields();
    void ChangeTasksPendingFlag(bool value);
    bool CheckEndTurn();
    void LogEndTurnState() const;

    /* Whether computers play the game alone, without a player or a remote team.
     */
    static bool IsDemoMode();

    bool CreateBuilding(ResourceID unit_type, Point position, Task* task);
    void Init(uint16_t team);
    int32_t GetPredictedAttack(const SpottedUnit& target, int32_t caution_level);
    int16_t** GetDamagePotentialMap(UnitInfo* unit, int32_t caution_level);
    int16_t** GetDamagePotentialMap(ResourceID unit_type, int32_t caution_level);
    int32_t GetDamagePotential(UnitInfo* unit, Point site, int32_t caution_level);
    int32_t GetCachedDamagePotential(UnitInfo* unit, Point site, int32_t caution_level) const;
    int32_t GetModelDamagePotential(UnitInfo* unit, Point site, int32_t caution_level) const;

    /* Whether the team thinks an enemy sees the unit on the site. Among equally safe stops, the unseen ones come first.
     */
    bool IsInEnemySight(UnitInfo* unit, Point site);

    /* The threat model brought up to date for queries, nullptr while there is no map.
     */
    const ThreatModel* GetThreatModel();

    /* The reaction fire on the unit when it stops on the site and fires the given shots that it has left, from the
     * threat model. The reactors carry the defenders' shots left from one stop to the next.
     */
    ThreatModel::StopResult SimulateStop(UnitInfo* unit, Point site, int32_t shots,
                                         std::vector<ThreatModel::Reactor>& reactors);

    /* Next turn's fire at the unit that fired from the site, from the threat model, without the excluded records.
     */
    int32_t GetNextTurnFire(UnitInfo* unit, Point site, const std::vector<const SpottedUnit*>& excluded);

    /* The damage of the mines that the team knows or suspects on the site to the unit, the threat model's damage
     * without fire.
     */
    int32_t GetMineDamage(UnitInfo* unit, Point site);

    void ClearZone(Zone* zone);
    void WithdrawZone(Zone* zone);
    /* The weight table of the unit type without stealth types, which the stealth manager builds, and without buildings
     * for flag 1 and regenerating units for flag 2.
     */
    WeightTable GetFilteredWeightTable(ResourceID unit_type, uint16_t flags);

    /* The share in thousandths of the unit type among the mobile units of the weight table of the target type, with
     * the weights of the team's strategy: how much of the effort against such a target falls to the unit type.
     */
    int32_t GetCounterShare(ResourceID unit_type, ResourceID target_type);

    /* The type that builds the unit type for the team by the game rules, INVALID_ID when none does.
     */
    ResourceID GetBuilderType(ResourceID unit_type) const;

    /* The factory types that build the types of the table: the given one first if it does, the others by the weight
     * of their best type. The given one alone when the table offers no type.
     */
    std::vector<ResourceID> GetFactoryTypes(const WeightTable& table, ResourceID first_type) const;

    void SetInfoMapPoint(Point site);

    /* Whether the team searches for an enemy team in play of which it holds no record.
     */
    bool IsSearching() const;

    /* The last-seen cell of the newest lost contact, otherwise the given site.
     */
    Point GetSearchPoint(Point site) const;

    /* Whether an explorer that moves over the surfaces has searched the site. A kill zone counts as searched, and the
     * edge of a kill zone not seen since its newest loss as not searched. While the search runs, the cells near a lost
     * contact come first.
     */
    bool IsSearched(Point site, uint32_t surfaces) const;

    /* The cell nearest to the site on the edge of a kill zone not seen since its newest loss, with the surfaces of all
     * such cells; false when there is none.
     */
    bool FindReconPoint(Point site, Point& point, uint32_t& surfaces) const;

    const KillZoneMap& GetKillZones() const;

    /* The cells that the team's units of the type get to, as the map was when the turn first asked for them.
     */
    const ReachMap& GetReachMap(ResourceID unit_type);

    /* The groups of cells between which the team's units of the type get on their own way, as the map was when the turn
     * first asked for them.
     */
    const WayMap& GetWayMap(ResourceID unit_type);

    /* Notes that a trip to clear the rubble or mine on the site was blocked. The team leaves the site out for some
     * turns.
     */
    void AddBlockedClearing(Point site);

    /* Whether the team leaves out the rubble or mine on the site, as a trip there was blocked a short time ago.
     */
    bool IsClearingBlocked(Point site) const;

    /* The longest range among the armed mobile enemy units the team has spotted that can fire at a unit of the type.
     */
    int32_t GetEnemyReach(ResourceID unit_type);

    /* Notes the loss of a unit in combat on the kill zone map, if it is the team's own or the team sees it.
     */
    void UnitLost(UnitInfo* unit);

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
