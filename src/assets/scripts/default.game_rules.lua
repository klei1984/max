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

-- Default builder capabilities shared by all teams
max_builder_capability_list = {
    [MAX_UNIT.CONSTRCT] = {
        MAX_UNIT.MININGST,
        MAX_UNIT.POWERSTN,
        MAX_UNIT.LIGHTPLT,
        MAX_UNIT.LANDPLT,
        MAX_UNIT.AIRPLT,
        MAX_UNIT.SHIPYARD,
        MAX_UNIT.COMMTWR,
        MAX_UNIT.DEPOT,
        MAX_UNIT.HANGAR,
        MAX_UNIT.DOCK,
        MAX_UNIT.HABITAT,
        MAX_UNIT.RESEARCH,
        MAX_UNIT.GREENHSE,
        MAX_UNIT.TRAINHAL,
        MAX_UNIT.BARRACKS
    },
    [MAX_UNIT.ENGINEER] = {
        MAX_UNIT.ADUMP,
        MAX_UNIT.FDUMP,
        MAX_UNIT.GOLDSM,
        MAX_UNIT.POWGEN,
        MAX_UNIT.CNCT_4W,
        MAX_UNIT.RADAR,
        MAX_UNIT.GUNTURRT,
        MAX_UNIT.ANTIAIR,
        MAX_UNIT.ARTYTRRT,
        MAX_UNIT.ANTIMSSL,
        MAX_UNIT.LANDPAD,
        MAX_UNIT.BRIDGE,
        MAX_UNIT.WTRPLTFM,
        MAX_UNIT.BLOCK,
        MAX_UNIT.ROAD
    },
    [MAX_UNIT.LIGHTPLT] = {
        MAX_UNIT.SCOUT,
        MAX_UNIT.SURVEYOR,
        MAX_UNIT.ENGINEER,
        MAX_UNIT.REPAIR,
        MAX_UNIT.SPLYTRCK,
        MAX_UNIT.FUELTRCK,
        MAX_UNIT.GOLDTRCK,
        MAX_UNIT.SP_FLAK,
        MAX_UNIT.MINELAYR,
        MAX_UNIT.BULLDOZR,
        MAX_UNIT.CLNTRANS
    },
    [MAX_UNIT.LANDPLT] = {
        MAX_UNIT.CONSTRCT,
        MAX_UNIT.SCANNER,
        MAX_UNIT.TANK,
        MAX_UNIT.ARTILLRY,
        MAX_UNIT.ROCKTLCH,
        MAX_UNIT.MISSLLCH
    },
    [MAX_UNIT.AIRPLT] = {
        MAX_UNIT.FIGHTER,
        MAX_UNIT.BOMBER,
        MAX_UNIT.AIRTRANS,
        MAX_UNIT.AWAC
    },
    [MAX_UNIT.SHIPYARD] = {
        MAX_UNIT.FASTBOAT,
        MAX_UNIT.CORVETTE,
        MAX_UNIT.BATTLSHP,
        MAX_UNIT.SUBMARNE,
        MAX_UNIT.SEATRANS,
        MAX_UNIT.MSSLBOAT,
        MAX_UNIT.SEAMNLYR,
        MAX_UNIT.CARGOSHP
    },
    [MAX_UNIT.TRAINHAL] = {
        MAX_UNIT.COMMANDO,
        MAX_UNIT.INFANTRY
    }
}

-- Per-team, per-builder overrides (empty by default, missions can populate these)
-- Example: Override only LANDPLT for RED team:
--   max_builder_capability_list_overrides[MAX_TEAM.RED] = { [MAX_UNIT.LANDPLT] = { MAX_UNIT.TANK } }
-- Other builders (CONSTRCT, ENGINEER, etc.) will still use defaults for RED team.
max_builder_capability_list_overrides = {}

-- Get the buildable units list for a specific builder on a team
-- Uses per-builder override if available, otherwise falls back to default
local function max_get_buildable_list_for_builder(team, builder_type)
    local team_overrides = max_builder_capability_list_overrides[team]
    if team_overrides and team_overrides[builder_type] then
        return team_overrides[builder_type]
    end
    return max_builder_capability_list[builder_type]
end

-- Get all builder types (union of default and any team overrides)
local function max_get_all_builder_types(team)
    local builders = {}
    -- Add all default builders
    for builder, _ in pairs(max_builder_capability_list) do
        builders[builder] = true
    end
    -- Add any override-only builders (in case a team has a custom builder)
    local team_overrides = max_builder_capability_list_overrides[team]
    if team_overrides then
        for builder, _ in pairs(team_overrides) do
            builders[builder] = true
        end
    end
    return builders
end

function max_get_builder_type(team, unit_type)
    local builders = max_get_all_builder_types(team)
    for builder, _ in pairs(builders) do
        local buildable_list = max_get_buildable_list_for_builder(team, builder)
        if buildable_list then
            for _, buildable in ipairs(buildable_list) do
                if buildable == unit_type then
                    return builder
                end
            end
        end
    end
    return MAX_UNIT.INVALID_ID
end

function max_get_buildable_units(team, builder_type)
    local buildable_list = max_get_buildable_list_for_builder(team, builder_type)
    if buildable_list then
        return buildable_list
    end
    return {}
end

function max_is_buildable(team, unit_type)
    local builders = max_get_all_builder_types(team)
    for builder, _ in pairs(builders) do
        local buildable_list = max_get_buildable_list_for_builder(team, builder)
        if buildable_list then
            for _, buildable in ipairs(buildable_list) do
                if buildable == unit_type then
                    return true
                end
            end
        end
    end
    return false
end

max_clans_mission_loadout_registry = {}

local function max_get_default_mission_loadout(team, budget)
    local units = {}
    local cargos = {}

    table.insert(units, MAX_UNIT.CONSTRCT)
    table.insert(cargos, 40)

    table.insert(units, MAX_UNIT.ENGINEER)
    table.insert(cargos, 20)

    table.insert(units, MAX_UNIT.SURVEYOR)
    table.insert(cargos, 0)

    return units, cargos
end

function max_get_mission_loadout(team, clan_id, budget)
    local units, cargos

    if max_clans_mission_loadout_registry[clan_id] ~= nil then
        units, cargos = max_clans_mission_loadout_registry[clan_id](team, budget, max_get_default_mission_loadout)
    else
        units, cargos =
            max_get_default_mission_loadout(team, clan_id, strategy, budget, engineer_turns, constructor_turns)
    end

    return units, cargos
end
