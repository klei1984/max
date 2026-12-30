--[[
Copyright (c) 2025 M.A.X. Port Team

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
]]

local team = ...
local team_status

if
    max_has_attack_power(team, MAX_UNIT_CLASS.MOBILE_LAND_SEA) or
    max_has_attack_power(team, MAX_UNIT_CLASS.MOBILE_AIR) or
    max_has_attack_power(team, MAX_UNIT_CLASS.STATIONARY) or
    max_has_production_infrastructure(team) or
    max_has_construction_infrastructure(team)
then
    team_status = MAX_VICTORY_STATE.PENDING
else
    team_status = MAX_VICTORY_STATE.LOST
end

if team == MAX_TEAM.RED
then
    if team_status ~= MAX_VICTORY_STATE.LOST
    then
        if max_count_casualties(MAX_TEAM.RED, MAX_UNIT.RESEARCH) > 0
        then
            team_status = MAX_VICTORY_STATE.LOST
        else
            local red_team_alien_mobile_units_count = max_count_ready_units(MAX_TEAM.RED, MAX_UNIT.ALNPLANE) +
                  max_count_ready_units(MAX_TEAM.RED, MAX_UNIT.ALNTANK) +
                  max_count_ready_units(MAX_TEAM.RED, MAX_UNIT.ALNASGUN) +
                  max_count_ready_units(MAX_TEAM.RED, MAX_UNIT.JUGGRNT)

            local green_team_alien_mobile_units_count = max_count_ready_units(MAX_TEAM.GREEN, MAX_UNIT.ALNPLANE) +
                  max_count_ready_units(MAX_TEAM.GREEN, MAX_UNIT.ALNTANK) +
                  max_count_ready_units(MAX_TEAM.GREEN, MAX_UNIT.ALNASGUN) +
                  max_count_ready_units(MAX_TEAM.GREEN, MAX_UNIT.JUGGRNT)

            if (red_team_alien_mobile_units_count + green_team_alien_mobile_units_count) < 4
            then
                team_status = MAX_VICTORY_STATE.LOST
            else
                local is_last_turn = MAX_REGISTRY.TeamTurnValue >= MAX_REGISTRY.TeamTurnVictoryLimit

                if red_team_alien_mobile_units_count > 3
                then
                    team_status = is_last_turn and MAX_VICTORY_STATE.WON or MAX_VICTORY_STATE.GENERIC
                else
                    team_status = is_last_turn and MAX_VICTORY_STATE.LOST or MAX_VICTORY_STATE.PENDING
                end
            end
        end
    end
else
    if team_status ~= MAX_VICTORY_STATE.LOST
    then
       team_status = MAX_VICTORY_STATE.GENERIC
    end
end

return team_status
