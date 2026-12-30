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

#ifndef MESSAGE_HPP
#define MESSAGE_HPP

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "point.hpp"

enum MessageArgumentType : uint8_t {
    MESSAGE_ARGUMENT_INTEGER,
    MESSAGE_ARGUMENT_INDEX,
    MESSAGE_ARGUMENT_TEXT,
    MESSAGE_ARGUMENT_NOUN,
    MESSAGE_ARGUMENT_UNIT,
    MESSAGE_ARGUMENT_TEAM,
    MESSAGE_ARGUMENT_POINT,
    MESSAGE_ARGUMENT_LIST,
};

class Message;
class SmartFileReader;
class SmartFileWriter;

/* The key of text that stays as it is, which no language file has.
 */
static constexpr uint32_t Message_TextKey{0};

/* The key of messages that stand on lines of their own, which no language file has either.
 */
static constexpr uint32_t Message_LinesKey{0xffff};

/* What a message says about one unit. The message has it from the unit, which may be gone when the message is shown.
 */
struct MessageUnit {
    std::string noun;
    uint16_t serial;
    uint16_t mark;
    std::string name;
};

/* The name that the player typed for a team, or else the noun of its default name. The team has a name by its color in
 * any case.
 */
struct MessageTeam {
    std::string name;
    std::string noun;
    std::string color;
};

using MessageTeamLookup = MessageTeam (*)(const int64_t team);

struct MessageArgument {
    std::string name;
    MessageArgumentType type;
    std::variant<int64_t, std::string, MessageUnit, Point, std::vector<Message>> value;
};

/* A message of the game: the key of its pattern and the arguments that the pattern names. It holds no text of a
 * language, so it can be kept and shown in any language later. The names of arguments are lower case letters and
 * digits.
 */
class Message {
    uint32_t m_key;
    std::vector<MessageArgument> m_arguments;

public:
    explicit Message(const uint32_t key);

    /* Text that is the same in every language, such as what a player typed.
     */
    explicit Message(const std::string& text);

    /* Messages that stand on lines of their own, such as those of a report.
     */
    explicit Message(const std::vector<Message>& lines);

    /* A message of a save file. V70 has its text alone.
     */
    explicit Message(SmartFileReader& file);

    void FileSave(SmartFileWriter& file) const;

    /* A quantity in the number format of the language.
     */
    Message& AddInteger(const std::string& name, const int64_t number);

    /* A number that names something, such as a turn, in plain digits.
     */
    Message& AddIndex(const std::string& name, const int64_t number);

    /* Text that stays as it is.
     */
    Message& AddText(const std::string& name, const std::string& text);

    /* A noun of the language by its ID, which is the ID of the unit for a unit type.
     */
    Message& AddNoun(const std::string& name, const std::string& noun);

    Message& AddUnit(const std::string& name, const MessageUnit& unit);
    Message& AddTeam(const std::string& name, const uint8_t team);

    /* A place on the map, shown as the player counts the cells.
     */
    Message& AddPoint(const std::string& name, const Point point);

    /* Messages that the language joins, as in "A, B, and C".
     */
    Message& AddList(const std::string& name, const std::vector<Message>& items);

    [[nodiscard]] uint32_t GetKey() const;
    [[nodiscard]] const std::vector<MessageArgument>& GetArguments() const;
};

/* The mark of a unit as every language writes it.
 */
[[nodiscard]] std::string Message_GetRomanNumeral(uint16_t number);

#endif /* MESSAGE_HPP */
