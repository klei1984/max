/* Copyright (c) 2026 M.A.X. Port Team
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

#include "rpk_lua.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
}

struct ChunkResult {
    bool loaded{false};
    bool ran{false};
    std::string message;
};

/* Loads bytecode the way the game does, in binary mode only, and runs it. */
static ChunkResult RunBytecode(const std::vector<uint8_t>& bytecode) {
    ChunkResult result;
    lua_State* const lua = luaL_newstate();

    result.loaded =
        luaL_loadbufferx(lua, reinterpret_cast<const char*>(bytecode.data()), bytecode.size(), "chunk", "b") == LUA_OK;

    if (result.loaded) {
        result.ran = lua_pcall(lua, 0, 1, 0) == LUA_OK;
    }

    if (lua_isstring(lua, -1)) {
        result.message = lua_tostring(lua, -1);
    }

    lua_close(lua);

    return result;
}

TEST(RpkLua, CompilesToBytecodeThatRuns) {
    std::vector<uint8_t> bytecode;
    std::string error;

    ASSERT_TRUE(Rpk::CompileLua("local value = 6 * 7\nreturn value .. ''\n", "answer.lua", bytecode, error)) << error;

    ASSERT_GE(bytecode.size(), 4u);
    EXPECT_EQ(std::string(bytecode.begin(), bytecode.begin() + 4), "\x1bLua");

    const ChunkResult result = RunBytecode(bytecode);

    EXPECT_TRUE(result.loaded);
    EXPECT_TRUE(result.ran);
    EXPECT_EQ(result.message, "42");
}

TEST(RpkLua, SyntaxErrorNamesFileAndLine) {
    std::vector<uint8_t> bytecode;
    std::string error;

    EXPECT_FALSE(Rpk::CompileLua("local a = 1\nlocal b = = 2\n", "broken.lua", bytecode, error));
    EXPECT_EQ(error.rfind("broken.lua:2:", 0), 0u) << error;
}

TEST(RpkLua, RuntimeErrorKeepsFileAndLine) {
    std::vector<uint8_t> bytecode;
    std::string error;

    ASSERT_TRUE(Rpk::CompileLua("local a = 1\n\nreturn a.field\n", "rules.lua", bytecode, error)) << error;

    const ChunkResult result = RunBytecode(bytecode);

    EXPECT_TRUE(result.loaded);
    EXPECT_FALSE(result.ran);
    EXPECT_EQ(result.message, "rules.lua:3: attempt to index a number value (local 'a')");
}

TEST(RpkLua, RejectsBytecodeAsSource) {
    std::vector<uint8_t> bytecode;
    std::vector<uint8_t> again;
    std::string error;

    ASSERT_TRUE(Rpk::CompileLua("return 1", "one.lua", bytecode, error)) << error;
    EXPECT_FALSE(Rpk::CompileLua(std::string(bytecode.begin(), bytecode.end()), "one.lua", again, error));
}
