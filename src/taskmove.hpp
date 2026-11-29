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

#ifndef TASKMOVE_HPP
#define TASKMOVE_HPP

#include <vector>

#include "pathrequest.hpp"
#include "paths.hpp"
#include "task.hpp"

enum {
    TASKMOVE_RESULT_SUCCESS,
    TASKMOVE_RESULT_ALREADY_IN_RANGE,
    TASKMOVE_RESULT_BLOCKED,
    TASKMOVE_RESULT_CANCELLED,
};

class TaskMove : public Task {
    SmartPointer<UnitInfo> passenger;
    uint16_t minimum_distance;
    uint8_t caution_level;
    Point passenger_waypoint;
    Point transport_waypoint;
    Point destination_waypoint;
    ResourceID transporter_unit_type;
    Point passenger_destination;
    Point landing_zone_site;
    int32_t landing_zone_turn;
    ObjectArray<Point> planned_path;
    SmartPointer<Zone> zone;
    void (*result_callback)(Task* task, UnitInfo* unit, char result);
    bool finish_on_arrival;
    bool is_optional;
    bool move_order_issued;
    uint8_t path_result;

    void AttemptTransport();
    void AttemptTransportType(ResourceID unit_type);
    void FindWaypointUsingTransport();
    bool FindDropOffNear(Point center, uint32_t flags, const std::vector<Point>& claimed_sites, Point* site);
    void Search(bool mode);
    void Finished(int32_t result);
    void WithdrawZone();
    void ProcessPath(Point site, GroundPath* path);
    void RetryMove();
    void FindTransport(ResourceID unit_type);
    void TranscribeTransportPath(Point site, GroundPath* path);
    bool CheckAirPath();
    void MoveAirUnit();
    bool IsPathClear();
    void FindCurrentLocation();
    int32_t FindWaypoint();
    int32_t FindWalkWaypoint(int16_t** damage_potential_map, int32_t unit_hits);
    void MoveUnit(GroundPath* path);
    std::vector<Point> GetPlannedCells() const;

    /* The damage map that a walk of the passenger stops by, and the hits that make a cell too dangerous; null for an
     * air unit and for a move that fears no damage.
     */
    int16_t** GetWalkDamageMap(int32_t* unit_hits);

    /* Whether a walk of the passenger may pass the cell without stopping on it.
     */
    bool IsPassable(int16_t** damage_potential_map, int32_t unit_hits, Point site);

    /* The number of cells to the farthest safe cell that one turn of a walk from start reaches along the cells from
     * begin on; has_speed tells whether speed is left there.
     */
    uint32_t FindStop(Point start, const std::vector<Point>& cells, uint32_t begin, int32_t speed,
                      int32_t move_fraction, int16_t** damage_potential_map, int32_t unit_hits, bool* has_speed);

    /* Whether a walk from start along the cells can end every turn on a safe cell.
     */
    bool IsWalkSafe(Point start, const std::vector<Point>& cells, int32_t speed, int32_t move_fraction,
                    int16_t** damage_potential_map, int32_t unit_hits);

    /* Marks for the transporter the stretches of the cells after site that the passenger cannot walk across safely.
     */
    void CarryDangerousStretches(Point site, const std::vector<Point>& cells, std::vector<bool>& carried);

    static void PathResultCallback(Task* task, PathRequest* path_request, Point destination, GroundPath* path,
                                   uint8_t result);
    static void FullPathResultCallback(Task* task, PathRequest* path_request, Point destination, GroundPath* path,
                                       uint8_t result);
    static void DirectPathResultCallback(Task* task, PathRequest* path_request, Point destination, GroundPath* path,
                                         uint8_t result);
    static void BlockedPathResultCallback(Task* task, PathRequest* path_request, Point destination, GroundPath* path,
                                          uint8_t result);
    static void ActualPathResultCallback(Task* task, PathRequest* path_request, Point destination, GroundPath* path,
                                         uint8_t result);
    static void PathCancelCallback(Task* task, PathRequest* path_request);

public:
    TaskMove(UnitInfo* unit, Task* task, uint16_t minimum_distance, uint8_t caution_level, Point destination,
             void (*result_callback)(Task* task, UnitInfo* unit, char result));
    TaskMove(UnitInfo* unit, void (*result_callback)(Task* task, UnitInfo* unit, char result));
    ~TaskMove();

    int32_t GetCautionLevel(UnitInfo& unit);
    std::string WriteStatusLog() const;
    uint8_t GetType() const;
    void AddUnit(UnitInfo& unit);
    void Init();
    void BeginTurn();
    void EndTurn();
    bool Execute(UnitInfo& unit);
    void RemoveSelf();
    void RemoveUnit(UnitInfo& unit);
    void EventZoneCleared(Zone* zone, bool status);

    void SetFinishOnArrival(bool value);
    void SetOptional(bool value);
    UnitInfo* GetPassenger();
    Point GetDestination();
    void SetDestination(Point site);
    ResourceID GetTransporterType() const;
    Point GetTransporterWaypoint() const;
    void RemoveTransport();
    bool IsReadyForTransport();

    /* The drop-off is held by a unit of the team; true once that has lasted since before the previous turn.
     */
    bool IsLandingZoneOverdue();

    /* Moves the drop-off to the nearest other cell the passenger can enter; false when there is none.
     */
    bool ChangeDropOff();

    static UnitInfo* FindUnit(SmartList<UnitInfo>* units, uint16_t team, ResourceID unit_type);

    /* Cells that other units of the team, in the same layer as unit, are moving to.
     */
    static std::vector<Point> GetClaimedSites(UnitInfo* unit);
};

#endif /* TASKMOVE_HPP */
