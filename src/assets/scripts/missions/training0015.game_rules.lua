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

max_builder_capability_list = {
    [MAX_UNIT.CONSTRCT] = {
        MAX_UNIT.MININGST, MAX_UNIT.LIGHTPLT, MAX_UNIT.LANDPLT, MAX_UNIT.COMMTWR, MAX_UNIT.DEPOT, MAX_UNIT.HABITAT, MAX_UNIT.RESEARCH, MAX_UNIT.GREENHSE, MAX_UNIT.TRAINHAL
    },
    [MAX_UNIT.ENGINEER] = {
        MAX_UNIT.ADUMP, MAX_UNIT.FDUMP, MAX_UNIT.GOLDSM, MAX_UNIT.POWGEN, MAX_UNIT.CNCT_4W, MAX_UNIT.RADAR, MAX_UNIT.GUNTURRT
    },
    [MAX_UNIT.LIGHTPLT] = {
        MAX_UNIT.SCOUT, MAX_UNIT.SURVEYOR, MAX_UNIT.ENGINEER, MAX_UNIT.REPAIR, MAX_UNIT.SPLYTRCK
    },
    [MAX_UNIT.LANDPLT] = {
        MAX_UNIT.CONSTRCT, MAX_UNIT.TANK, MAX_UNIT.ARTILLRY, MAX_UNIT.ROCKTLCH
    },
    [MAX_UNIT.TRAINHAL] = {
        MAX_UNIT.COMMANDO, MAX_UNIT.INFANTRY
    }
}
