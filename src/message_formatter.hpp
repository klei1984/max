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

#ifndef MESSAGE_FORMATTER_HPP
#define MESSAGE_FORMATTER_HPP

#include <unicode/listformatter.h>
#include <unicode/locid.h>
#include <unicode/msgfmt.h>
#include <unicode/numberformatter.h>
#include <unicode/rbnf.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "language.hpp"
#include "message.hpp"
#include "text.h"

/* Turns messages into text by the patterns, nouns and rules of one language. A message without a pattern in the
 * language goes to the formatter of the fallback, which shows all of it in its own language. From another variant of
 * the same language, as en_us is for en_gb, the formatter takes only the pattern.
 *
 * A pattern shows the argument x at {x}. Other names come from the argument too: {x_gender} of a noun, unit, team or
 * list, {x_type}, {x_serial} and {x_mark} of a unit, {x_named} of a unit or team, "yes" if the player typed the name or
 * else "no", {x_color}, the name of a team by its color, {x_count} of a list and {x_lines}, its items on lines of their
 * own, and the forms of the noun of a noun, unit or team, as {x_acc}, which are empty for a team with a typed name. The
 * name by the color has them too, as {x_color_acc}. A number, and the serial number of a unit, go through the rule sets
 * of the language, as {x_loc} and {x_serial_loc}. A name that ends in "_cap" starts with a capital letter.
 *
 * The objects belong to ICU's data, so a formatter must be gone before ICU is reset.
 */
class MessageFormatter {
    using Value = std::variant<int64_t, std::string>;

    struct Name {
        std::string text;
        std::string argument;
        std::string suffix;
        bool is_capital;
    };

    /* Text of a pattern and the index of the name that follows, -1 at the end.
     */
    struct Piece {
        std::string text;
        int32_t name;
    };

    /* A pattern that only places its arguments is joined from its pieces, any other has a format of ICU, which finds
     * the value and the text of each name.
     */
    struct Pattern {
        std::vector<Name> names;
        std::vector<Piece> pieces;
        std::vector<icu::UnicodeString> icu_names;
        std::unique_ptr<icu::MessageFormat> format;
    };

    const Language& m_language;
    const MessageTeamLookup m_get_team;
    const icu::Locale m_locale;
    std::unique_ptr<MessageFormatter> m_fallback;
    std::unordered_map<uint32_t, Pattern> m_patterns;
    const icu::number::LocalizedNumberFormatter m_number_format;
    const icu::number::LocalizedNumberFormatter m_compact_format;
    const icu::number::LocalizedNumberFormatter m_rounded_format;
    std::unique_ptr<icu::RuleBasedNumberFormat> m_rule_format;
    std::unique_ptr<icu::ListFormatter> m_list_formatter;
    std::set<std::string> m_faults;

    void Report(const std::string& fault);

    [[nodiscard]] const std::string* FindMessage(const uint32_t key) const;
    [[nodiscard]] static int32_t AddName(Pattern& pattern, const std::string& text);
    [[nodiscard]] Pattern Compile(const std::string& text) const;
    [[nodiscard]] const Pattern& GetPattern(const uint32_t key);

    [[nodiscard]] std::string GetNounPlace(const std::string& noun) const;
    [[nodiscard]] std::string GetNoun(const std::string& noun, const std::string& form);
    [[nodiscard]] std::string GetNounGender(const std::string& noun) const;
    [[nodiscard]] std::string GetUnitName(const MessageUnit& unit);
    [[nodiscard]] std::string GetGender(const MessageArgument& argument) const;
    [[nodiscard]] std::string GetListGender(const std::vector<Message>& items) const;
    [[nodiscard]] std::string JoinList(const std::vector<Message>& items);
    [[nodiscard]] std::string JoinLines(const std::vector<Message>& items);
    [[nodiscard]] std::string Capitalize(const std::string& text) const;

    [[nodiscard]] std::optional<Value> FormatByRule(const int64_t number, const std::string& rule);
    [[nodiscard]] std::optional<Value> FindValue(const MessageArgument& argument, const std::string& suffix);
    [[nodiscard]] Value GetValue(const Name& name, const Message& message);

    [[nodiscard]] std::string FormatNumber(const int64_t number) const;
    [[nodiscard]] std::string JoinPieces(const Pattern& pattern, const std::vector<Value>& values) const;
    [[nodiscard]] std::string FormatWithIcu(const Pattern& pattern, const std::vector<Value>& values) const;

public:
    /* The languages are a language and its fallbacks in turn, and the formatter is for the one at the index.
     */
    MessageFormatter(const std::vector<const Language*>& languages, const MessageTeamLookup get_team,
                     const size_t index = 0);

    /* A message that cannot be formatted names its key, and the log tells the reason once.
     */
    [[nodiscard]] std::string Format(const Message& message);

    /* A number for a field: the first of "1,234", "1.2K" and "1K" that fits, or else the narrowest of them. The short
     * forms of the fallbacks follow those of the language.
     */
    [[nodiscard]] std::string FormatNumber(const int64_t number, const int32_t width,
                                           const text_width_func get_width) const;
};

#endif /* MESSAGE_FORMATTER_HPP */
