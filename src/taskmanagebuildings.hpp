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

#ifndef TASKMANAGEBUILDINGS_HPP
#define TASKMANAGEBUILDINGS_HPP

#include <vector>

#include "cargo.hpp"
#include "taskcreatebuilding.hpp"

class AccessMap;
class Complex;

class TaskManageBuildings : public Task {
    /* A site costs half a cell of distance per material lost within this many cells.
     */
    static constexpr int32_t SiteKillZoneRange{4};

    /* A site of a building that makes units loses half a cell of distance per cell it lies nearer than this to the
     * front. A support building's site gains half a cell per cell of front distance without a limit.
     */
    static constexpr int32_t SiteFrontRange{8};

    /* The gold a complex can refine in a turn counts this part of its gold stock: a twentieth.
     */
    static constexpr int32_t GoldStockTurns{20};

    /* A complex that mines gold stocks raw materials and fuel for this many turns of their use, but not less than the
     * minimum.
     */
    static constexpr int32_t RawReserveTurns{3};
    static constexpr int32_t FuelReserveTurns{10};
    static constexpr int32_t ReserveMinimum{500};

    /* The farthest, in cells, that a fuel store stands from the power building that it supplies.
     */
    static constexpr int32_t FuelStoreRange{4};

    /* What a fuel store's site loses for every turn that the supply of its power building lasts already, up to the most
     * turns. A site without a power building in range loses as much as one with the longest supply.
     */
    static constexpr int32_t FuelTurnValue{100};
    static constexpr int32_t FuelTurnsMax{50};

    /* Once the other mining needs are met, the gold demand that has a mining station planned on a gold deposit.
     */
    static constexpr int32_t GoldDepositDemand{8};

    /* The source of a mining change that is not a cargo type: the station's capacity not yet in use.
     */
    static constexpr int32_t FreeCapacity{0};

    /* The most that a mining station mines in a turn, all cargo types together, before the team's mining factor.
     */
    static constexpr int32_t StationCapacity{16};

    /* A complex's stock and storage capacity, and per turn what its buildings use and what its mining stations yield
     * by the team's mining factor.
     */
    struct ComplexEconomy {
        Cargo stock;
        Cargo capacity;
        Cargo usage;
        Cargo yield;
    };

    /* The gold of a complex in a turn: the refineries built in it, the refineries the team has planned and how many of
     * them rank with the replacement mining stations, the gold of its yield and of a twentieth of its stock that all
     * these refineries leave, and the gold its storage cannot take in with the refineries built.
     */
    struct GoldBalance {
        int32_t refineries;
        int32_t planned;
        int32_t urgent;
        int32_t left;
        int32_t lost;
    };

    Point building_site;
    SmartList<UnitInfo> units;
    SmartList<TaskCreateBuilding> tasks;
    Cargo cargo_demand;
    int32_t mining_turn{-1};
    // the raw materials per turn that the mining stations lack for a further factory
    int32_t factory_demand{0};

    struct Block {
        int8_t d1;
        int8_t d2;
        int8_t d3;
        int8_t d4;
    };

    /* The work that waits for the factories of a type: the orders without a factory, the build turns of these orders
     * and of the builds under way, and the factories that share them, standing or coming.
     */
    struct FactoryWork {
        ResourceID factory_type;
        int32_t orders;
        int32_t turns;
        int32_t factories;
    };

    /* A repair shop of the team, built or planned.
     */
    struct Shop {
        ResourceID unit_type;
        Rect bounds;
    };

    /* What a repair shop site has to keep clear of: the cells of the buildings, built or planned, that its ring may not
     * hold, and the shops of its type it keeps its distance from.
     */
    struct ShopSite {
        std::vector<uint8_t> buildings;
        std::vector<Rect> same_type;
    };

    /* The front that a site search reads: the middle cells of the team's kill zones, and the front distance up to which
     * a site's value grows, in the units of Access_GetApproximateDistance().
     */
    struct SiteFront {
        std::vector<Point> zones;
        int32_t limit;
    };

    /* A power building of the team that burns fuel, standing or with its site taken: its cells, the fuel it burns per
     * turn, and what the fuel stores that supply it hold when full.
     */
    struct FuelUser {
        Rect bounds;
        int32_t usage;
        int32_t supply;
    };

    /* A fuel store of the team, standing or with its site taken: its cells and what it holds when full.
     */
    struct FuelStore {
        Rect bounds;
        int32_t capacity;
    };

    /* The ways out of the team's factories and repair shops that a site search keeps: the cells they take, and for
     * the building whose site it seeks, the surfaces of its own way out, none if it keeps none, the steps from each
     * cell to the nearest open cell on them, and the cells of a sea where its units cannot pass land.
     */
    struct WayMap {
        std::vector<uint8_t> ways;
        uint8_t surfaces;
        std::vector<uint16_t> steps;
        std::vector<uint8_t> seas;
    };

    void FillMap(uint16_t** construction_map, int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, int32_t fill_value);
    uint16_t** CreateMap();
    void DeleteMap(uint16_t** construction_map);
    void MarkMiningAreas(uint16_t** construction_map);
    void MarkBuildingAreas(uint16_t** construction_map, int32_t area_expanse, int32_t area_offset);
    void FindBuilderCells(std::vector<uint8_t>& cells, ResourceID unit_type, TaskCreateBuilding* task);
    void ClearBuildingAreas(uint16_t** construction_map, ResourceID unit_type);
    void MarkUnreachedSites(uint16_t** construction_map, TaskCreateBuilding* task, ResourceID unit_type);
    void ClearPathways(uint16_t** construction_map, Rect bounds, int32_t unit_size);
    void ClearPlannedBuildings(uint16_t** construction_map, TaskCreateBuilding* task, ResourceID unit_type,
                               uint16_t task_priority);
    void FindWaySurfaces(std::vector<uint8_t>& surfaces, TaskCreateBuilding* task, bool with_plans);
    void FindWays(WayMap& way_map, ResourceID unit_type, TaskCreateBuilding* task);
    static void MarkWays(uint16_t** construction_map, const WayMap& way_map);
    static bool HasWayOut(const WayMap& way_map, Point site, int32_t unit_size, bool needs_sea);
    void FindShops(std::vector<Shop>& shops, TaskCreateBuilding* task);
    void MarkShopRings(uint16_t** construction_map, TaskCreateBuilding* task);
    void FindShopObstacles(ShopSite& shop_site, TaskCreateBuilding* task);
    static bool IsShopRingFree(const ShopSite& shop_site, Point site, int32_t unit_size);
    int32_t GetShopSpacing(Point site, int32_t unit_size);
    bool IsShopSpaced(const ShopSite& shop_site, Point site, int32_t unit_size);
    int32_t FindFrontBase(Point site);
    bool IsShopNearBase(Point site);
    static bool FillBlockMap(int32_t ul1, int32_t lr1, int32_t ul2, int32_t lr2, int8_t* address_a, int8_t* address_b);
    void ClearBlocks(uint16_t** construction_map, struct Block** block_map, Rect bounds, int32_t area_marker,
                     int32_t unit_size);
    void LimitBlockSize(uint16_t** construction_map, int32_t unit_size);
    static int32_t FindFuelUser(const std::vector<FuelUser>& fuel_users, const Rect& store);
    void FindFuelUsers(std::vector<FuelUser>& fuel_users, TaskCreateBuilding* task);
    int32_t EvaluateFuelSite(const std::vector<FuelUser>& fuel_users, Point site, ResourceID unit_type);
    int32_t EvaluateSiteValue(uint16_t** construction_map, Point site, ResourceID unit_type, const SiteFront& front,
                              const std::vector<FuelUser>& fuel_users, bool is_pulled);
    bool IsFavorableMiningSite(Point site);
    bool IsViableMiningSite(uint16_t** construction_map, int32_t ulx, int32_t uly, int32_t lrx, int32_t lry);
    bool IsSafeSite(uint16_t** construction_map, Point site, ResourceID unit_type);
    int32_t GetSiteRank(uint16_t** construction_map, ResourceID unit_type, Point site, const ShopSite* shop_site,
                        bool needs_land_access, const WayMap& way_map);
    bool EvaluateSite(uint16_t** construction_map, ResourceID unit_type, TaskCreateBuilding* task, Point& site,
                      const ShopSite* shop_site, bool needs_land_access, const WayMap& way_map);
    bool FindSite(ResourceID unit_type, TaskCreateBuilding* task, Point& site, uint16_t task_priority);
    int32_t GetUnitCount(ResourceID unit_type, uint16_t task_priority);
    bool IsSupremeTeam(uint16_t team);
    int32_t GetHighestGreenHouseCount(uint16_t team);
    bool CreateBuildings(int32_t building_demand, ResourceID unit_type, uint16_t task_priority);
    static FactoryWork& GetFactoryWork(std::vector<FactoryWork>& works, ResourceID factory_type);
    static bool HasMoreWork(const FactoryWork& work, const FactoryWork& other);
    void FindFactoryWork(std::vector<FactoryWork>& works);
    void DropFactoryProjects(const std::vector<FactoryWork>& works);
    bool RaiseProject(ResourceID unit_type, uint16_t task_priority);
    bool PlanFactories();
    bool PlanBuilderFactory();
    bool PlanNextBuildJob();
    static void UpdateCargoDemand(int16_t* limit, int16_t* material, int32_t max_mining);
    ComplexEconomy GetComplexEconomy(Complex* complex);
    void MoveMining(UnitInfo& station, ComplexEconomy& economy, int32_t from_type, int32_t to_type);
    void RaiseMining(Complex* complex, ComplexEconomy& economy, int32_t cargo_type, int32_t target, int32_t from_type);
    void BalanceMining(Complex* complex, ComplexEconomy& economy, int32_t cargo_type, int32_t reserve_turns);
    void MineTowardGold();
    Complex* FindMainComplex();

    /* The gold balance of the complex with its economy.
     */
    GoldBalance GetGoldBalance(Complex* complex, const ComplexEconomy& economy);

    void PlanRefineries();

    /* Whether more gold is wanted: the refineries of the main complex, built and planned, use its gold yield and a
     * twentieth of its gold stock, and its storage takes in its gold. Without a main complex, more gold is wanted.
     */
    bool IsGoldWanted();

    void UpdateMiningNeeds();
    void MakeConnectors(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, Task* task);
    bool CheckNeeds();
    void ClearAreasNearBuildings(AccessMap& access_map, int32_t area_expanse, TaskCreateBuilding* task);
    void EvaluateDangers(AccessMap& access_map, TaskCreateBuilding* task);
    void MarkDefenseRing(uint16_t** construction_map, AccessMap& access_map, Rect bounds, int32_t value);
    void MarkDefenseSites(uint16_t** construction_map, AccessMap& access_map, TaskCreateBuilding* task, int32_t value);
    void ClearDefenseSites(AccessMap& access_map, ResourceID unit_type, TaskCreateBuilding* task,
                           uint16_t task_priority);
    void FindReachedCells(std::vector<uint8_t>& reached, uint32_t target_types);
    void FindRingDepths(std::vector<int32_t>& depths, TaskCreateBuilding* task, const Rect* building);
    void ClearIdleDefenseSites(uint16_t** construction_map, AccessMap& access_map, ResourceID unit_type,
                               TaskCreateBuilding* task, const Rect* building, std::vector<int32_t>& depths);
    bool IsSiteWithinRadarRange(Point site, int32_t unit_range, TaskCreateBuilding* task);
    int32_t GetRadarCoverRange(ResourceID unit_type, int32_t range, int32_t radar_scan,
                               std::vector<int32_t>& enemy_reaches);
    void UpdateAccessMap(AccessMap& access_map, TaskCreateBuilding* task);
    bool EvaluateNeedForRadar(AccessMap& access_map, TaskCreateBuilding* task);
    bool MarkBuildings(AccessMap& access_map, Point& site, int32_t planned_connector_marker);
    void MarkUnreachedSquares(AccessMap& access_map);
    void MarkConnections(AccessMap& access_map, Point site, int32_t value);
    void UpdateConnectors(AccessMap& access_map, int32_t ulx, int32_t uly, int32_t lrx, int32_t lry);
    int32_t GetConnectionDistance(AccessMap& access_map, Point& site1, Point site2, uint16_t team, int32_t value);
    bool ConnectBuilding(AccessMap& access_map, Point site, int32_t value);
    bool ReconnectBuilding(AccessMap& access_map, Rect* bounds, int32_t value);
    static bool FindMarkedSite(AccessMap& access_map, Rect* bounds);
    static bool IsConnectionWanted(ResourceID unit_type);
    static uint16_t GetConnectorPriority(ResourceID unit_type);
    void RankPlannedConnectors();
    void OpenShutFactories();
    bool BuildsGunTurrets();
    void OrderPointDefense(TaskCreateBuilding& building, uint16_t task_priority);

public:
    TaskManageBuildings(uint16_t team, Point site);
    ~TaskManageBuildings();

    std::string WriteStatusLog() const;
    uint8_t GetType() const;
    bool IsNeeded();
    void AddUnit(UnitInfo& unit);
    void Init();
    void BeginTurn();
    void ChildComplete(Task* task);
    void EndTurn();
    void RemoveSelf();
    void RemoveUnit(UnitInfo& unit);
    void EventUnitDestroyed(UnitInfo& unit);

    void AddCreateOrder(TaskCreateBuilding* task);
    bool CheckPower();
    void CheckWorkers();
    bool FindDefenseSite(ResourceID unit_type, TaskCreateBuilding* task, Point& site, int32_t value,
                         uint16_t task_priority, const Rect* building);
    bool FindSiteForRadar(TaskCreateBuilding* task, Point& site);
    bool ChangeSite(TaskCreateBuilding* task, Point& site);
    void BuildBridge(Point site, Task* task);
    bool CreateBuilding(ResourceID unit_type, Task* task, uint16_t task_priority);

    /* Whether the manager plans the factories for the unit orders that wait: once the team has its first Light and
     * Heavy Vehicle Plant, standing or under construction. Before that each order asks for its own.
     */
    bool PlansFactories();

    bool ReconnectBuildings();

    /* Plans a boardwalk, a bridge, on every free water cell beside the team's large buildings that its builders get to,
     * from the start of the construction on.
     */
    void PlanBoardwalks();

    /* Whether the cell lies beside a large building of the team, standing or ordered, that gets boardwalks.
     */
    bool IsBoardwalkWanted(Point site);
};

/* The distance from the site to the team's front, the nearest of the kill zones' middle cells or enemy base circle
 * edge, in the units of Access_GetApproximateDistance(), 0 inside an enemy base circle, -1 while the team knows
 * neither.
 */
int32_t TaskManageBuildings_GetFrontDistance(uint16_t team, Point site, const std::vector<Point>& zones);

#endif /* TASKMANAGEBUILDINGS_HPP */
