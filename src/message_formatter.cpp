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

#include "message_formatter.hpp"

#include <SDL3/SDL.h>
#include <unicode/bytestream.h>
#include <unicode/casemap.h>
#include <unicode/gender.h>
#include <unicode/messagepattern.h>
#include <unicode/stringoptions.h>

#include <format>
#include <stdexcept>
#include <string_view>

/* The pattern of the name of a unit that the player has not named.
 */
static constexpr uint32_t MessageFormatter_UnitNameKey{0x1ed9};

/* Stands behind the name of an argument for the text that the argument shows.
 */
static constexpr std::u16string_view MessageFormatter_TextMark{u"Text"};

static void MessageFormatter_Check(const UErrorCode status);
static icu::UnicodeString MessageFormatter_PlaceTexts(const icu::MessagePattern& parts);
static std::string MessageFormatter_ToUtf8(const icu::UnicodeString& text);
static std::string MessageFormatter_FormatInteger(const icu::number::LocalizedNumberFormatter& format,
                                                  const int64_t number);
static std::string MessageFormatter_GetRomanNumeral(uint16_t number);

/* Throws an error if ICU reports one.
 */
void MessageFormatter_Check(const UErrorCode status) {
    if (U_FAILURE(status)) {
        throw std::runtime_error(u_errorName(status));
    }
}

/* The pattern with the text of an argument wherever the pattern only shows it, so that every number goes through
 * FormatNumber(). A message format of ICU groups the digits of a number even if the language leaves four of them whole.
 */
icu::UnicodeString MessageFormatter_PlaceTexts(const icu::MessagePattern& parts) {
    const icu::UnicodeString& source = parts.getPatternString();
    std::vector<int32_t> names;
    icu::UnicodeString result;
    int32_t position{0};

    for (int32_t i = 0; i < parts.countParts(); ++i) {
        const icu::MessagePattern::Part& part = parts.getPart(i);
        const UMessagePatternPartType type = part.getType();

        if (type == UMSGPAT_PART_TYPE_ARG_START) {
            names.push_back(i + 1);

            if (part.getArgType() == UMSGPAT_ARG_TYPE_NONE) {
                const int32_t end = parts.getPart(names.back()).getLimit();

                result.append(source, position, end - position).append(MessageFormatter_TextMark);
                position = end;
            }

        } else if (type == UMSGPAT_PART_TYPE_ARG_LIMIT) {
            names.pop_back();

        } else if (type == UMSGPAT_PART_TYPE_REPLACE_NUMBER && parts.getPluralOffset(names.back() + 1) == 0) {
            const icu::UnicodeString name = parts.getSubstring(parts.getPart(names.back()));

            result.append(source, position, part.getIndex() - position);
            result.append(u'{').append(name).append(MessageFormatter_TextMark).append(u'}');
            position = part.getLimit();
        }
    }

    return result.append(source, position, source.length() - position);
}

std::string MessageFormatter_ToUtf8(const icu::UnicodeString& text) {
    std::string result;

    text.toUTF8String(result);

    return result;
}

std::string MessageFormatter_FormatInteger(const icu::number::LocalizedNumberFormatter& format, const int64_t number) {
    UErrorCode status{U_ZERO_ERROR};
    const std::string result = MessageFormatter_ToUtf8(format.formatInt(number, status).toString(status));

    MessageFormatter_Check(status);

    return result;
}

std::string MessageFormatter_GetRomanNumeral(uint16_t number) {
    static constexpr struct {
        uint16_t value;
        const char* digits;
    } Numerals[] = {{1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"}, {50, "L"},
                    {40, "XL"},  {10, "X"},   {9, "IX"},  {5, "V"},    {4, "IV"},  {1, "I"}};
    std::string result;

    for (const auto& numeral : Numerals) {
        while (number >= numeral.value) {
            number -= numeral.value;
            result += numeral.digits;
        }
    }

    return result;
}

MessageFormatter::MessageFormatter(const std::vector<const Language*>& languages, const MessageTeamLookup get_team,
                                   const size_t index)
    : m_language(*languages[index]),
      m_get_team(get_team),
      m_locale(m_language.GetTag().c_str()),
      m_number_format(icu::number::NumberFormatter::withLocale(m_locale)),
      m_compact_format(m_number_format.notation(icu::number::Notation::compactShort())),
      m_rounded_format(m_compact_format.precision(icu::number::Precision::integer())) {
    if (index + 1 < languages.size()) {
        m_fallback = std::make_unique<MessageFormatter>(languages, get_team, index + 1);
    }
}

/* Logs a fault once.
 */
void MessageFormatter::Report(const std::string& fault) {
    if (m_faults.insert(fault).second) {
        SDL_Log("MessageFormatter: %s: %s.", m_language.GetTag().c_str(), fault.c_str());
    }
}

/* The pattern of a message in the language, or in the first of its fallbacks that is a variant of it and has one.
 */
const std::string* MessageFormatter::FindMessage(const uint32_t key) const {
    const std::string* result = m_language.FindMessage(key);

    if (m_fallback && (!result || result->empty()) &&
        Language_GetSubtag(m_fallback->m_language.GetTag()) == Language_GetSubtag(m_language.GetTag())) {
        result = m_fallback->FindMessage(key);
    }

    return result;
}

/* The index of a name in the list of the pattern, which has each name once.
 */
int32_t MessageFormatter::AddName(Pattern& pattern, const std::string& text) {
    static constexpr std::string_view Capital{"_cap"};
    const size_t end = text.find('_');
    size_t result{0};

    while (result < pattern.names.size() && pattern.names[result].text != text) {
        ++result;
    }

    if (result == pattern.names.size()) {
        Name name{text, text.substr(0, end), (end != std::string::npos) ? text.substr(end) : std::string(), false};

        if (name.suffix.ends_with(Capital)) {
            name.suffix.resize(name.suffix.size() - Capital.size());
            name.is_capital = true;
        }

        if (!name.suffix.empty()) {
            name.suffix.erase(0, 1);
        }

        pattern.names.push_back(std::move(name));
    }

    return static_cast<int32_t>(result);
}

MessageFormatter::Pattern MessageFormatter::Compile(const std::string& text) const {
    const icu::UnicodeString source = icu::UnicodeString::fromUTF8(text);
    UErrorCode status{U_ZERO_ERROR};
    const icu::MessagePattern parts(source, nullptr, status);
    icu::UnicodeString literal;
    int32_t position{0};
    bool is_simple{true};
    Pattern result;

    MessageFormatter_Check(status);

    for (int32_t i = 0; i < parts.countParts(); ++i) {
        const icu::MessagePattern::Part& part = parts.getPart(i);
        const UMessagePatternPartType type = part.getType();

        if (type == UMSGPAT_PART_TYPE_ARG_NAME || type == UMSGPAT_PART_TYPE_ARG_NUMBER) {
            const int32_t name = AddName(result, MessageFormatter_ToUtf8(parts.getSubstring(part)));

            result.pieces.push_back({MessageFormatter_ToUtf8(literal), name});
            literal.remove();

        } else if (type != UMSGPAT_PART_TYPE_ARG_LIMIT) {
            literal.append(source, position, part.getIndex() - position);

            if (type == UMSGPAT_PART_TYPE_ARG_START && part.getArgType() != UMSGPAT_ARG_TYPE_NONE) {
                is_simple = false;
            }
        }

        position = part.getLimit();
    }

    if (is_simple) {
        result.pieces.push_back({MessageFormatter_ToUtf8(literal), -1});

    } else {
        result.pieces.clear();
        result.format = std::make_unique<icu::MessageFormat>(MessageFormatter_PlaceTexts(parts), m_locale, status);

        MessageFormatter_Check(status);

        for (const Name& name : result.names) {
            result.icu_names.push_back(icu::UnicodeString::fromUTF8(name.text));
            result.icu_names.push_back(result.icu_names.back() + MessageFormatter_TextMark);
        }
    }

    return result;
}

const MessageFormatter::Pattern& MessageFormatter::GetPattern(const uint32_t key) {
    auto it = m_patterns.find(key);

    if (it == m_patterns.end()) {
        const std::string* const text = FindMessage(key);

        if (!text) {
            throw std::runtime_error("no language has it");
        }

        it = m_patterns.emplace(key, Compile(*text)).first;
    }

    return it->second;
}

/* Where the language keeps the texts of a noun, empty if it lacks the noun.
 */
std::string MessageFormatter::GetNounPlace(const std::string& noun) const {
    std::string result = "unit/" + noun;

    if (!m_language.FindText(result + "/name")) {
        result = "language/nouns/" + noun;

        if (!m_language.FindText(result + "/name")) {
            result.clear();
        }
    }

    return result;
}

/* A form of a noun, or its name if the form is empty. A noun that the language lacks comes from its fallback.
 */
std::string MessageFormatter::GetNoun(const std::string& noun, const std::string& form) {
    const std::string place = GetNounPlace(noun);
    std::string result;

    if (!place.empty()) {
        const std::string* text = m_language.FindText(place + (form.empty() ? "/name" : "/forms/" + form));

        if (!text) {
            Report(std::format("the noun {} lacks the form {}", noun, form));

            text = m_language.FindText(place + "/name");
        }

        result = *text;

    } else if (m_fallback) {
        result = m_fallback->GetNoun(noun, form);

    } else {
        Report(std::format("there is no noun {}", noun));

        result = noun;
    }

    return result;
}

std::string MessageFormatter::GetNounGender(const std::string& noun) const {
    const std::string place = GetNounPlace(noun);
    std::string result{"other"};

    if (!place.empty()) {
        const std::string* const gender = m_language.FindText(place + "/gender");

        if (gender) {
            result = *gender;
        }

    } else if (m_fallback) {
        result = m_fallback->GetNounGender(noun);
    }

    return result;
}

std::string MessageFormatter::GetUnitName(const MessageUnit& unit) {
    return unit.name.empty() ? Format(Message(MessageFormatter_UnitNameKey)
                                          .AddText("name", GetNoun(unit.noun, std::string()))
                                          .AddIndex("serial", unit.serial))
                             : unit.name;
}

/* The gender of what an argument names, empty if the argument names nothing.
 */
std::string MessageFormatter::GetGender(const MessageArgument& argument) const {
    std::string result;

    if (argument.type == MESSAGE_ARGUMENT_NOUN) {
        result = GetNounGender(std::get<std::string>(argument.value));

    } else if (argument.type == MESSAGE_ARGUMENT_UNIT) {
        result = GetNounGender(std::get<MessageUnit>(argument.value).noun);

    } else if (argument.type == MESSAGE_ARGUMENT_TEAM && m_get_team) {
        result = GetNounGender(m_get_team(std::get<int64_t>(argument.value)).noun);

    } else if (argument.type == MESSAGE_ARGUMENT_LIST) {
        result = GetListGender(std::get<std::vector<Message>>(argument.value));
    }

    return result;
}

/* The gender that the language gives to things named together. Each item has that of its first argument with a gender.
 */
std::string MessageFormatter::GetListGender(const std::vector<Message>& items) const {
    std::vector<UGender> genders;
    std::string result;

    for (const Message& item : items) {
        result.clear();

        for (const MessageArgument& argument : item.GetArguments()) {
            if (result.empty()) {
                result = GetGender(argument);
            }
        }

        genders.push_back((result == "masculine")  ? UGENDER_MALE
                          : (result == "feminine") ? UGENDER_FEMALE
                                                   : UGENDER_OTHER);
    }

    if (genders.size() != 1 || result.empty()) {
        UErrorCode status{U_ZERO_ERROR};
        const icu::GenderInfo* const info = icu::GenderInfo::getInstance(m_locale, status);

        MessageFormatter_Check(status);

        const UGender gender = info->getListGender(genders.data(), static_cast<int32_t>(genders.size()), status);

        MessageFormatter_Check(status);

        result = (gender == UGENDER_MALE) ? "masculine" : (gender == UGENDER_FEMALE) ? "feminine" : "other";
    }

    return result;
}

std::string MessageFormatter::JoinList(const std::vector<Message>& items) {
    std::vector<icu::UnicodeString> texts;
    icu::UnicodeString result;
    UErrorCode status{U_ZERO_ERROR};

    for (const Message& item : items) {
        texts.push_back(icu::UnicodeString::fromUTF8(Format(item)));
    }

    if (!m_list_formatter) {
        m_list_formatter.reset(icu::ListFormatter::createInstance(m_locale, status));

        MessageFormatter_Check(status);
    }

    m_list_formatter->format(texts.data(), static_cast<int32_t>(texts.size()), result, status);

    MessageFormatter_Check(status);

    return MessageFormatter_ToUtf8(result);
}

std::string MessageFormatter::JoinLines(const std::vector<Message>& items) {
    std::string result;

    for (size_t i = 0; i < items.size(); ++i) {
        result += (i > 0) ? "\n" : "";
        result += Format(items[i]);
    }

    return result;
}

/* The text with a capital first letter by the rules of the language.
 */
std::string MessageFormatter::Capitalize(const std::string& text) const {
    std::string result;
    icu::StringByteSink<std::string> sink(&result);
    UErrorCode status{U_ZERO_ERROR};

    icu::CaseMap::utf8ToTitle(m_locale.getName(), U_TITLECASE_WHOLE_STRING | U_TITLECASE_NO_LOWERCASE, nullptr, text,
                              sink, nullptr, status);

    MessageFormatter_Check(status);

    return result;
}

/* What a rule set makes of a number, nothing if neither the language nor its fallbacks have the rule set.
 */
std::optional<MessageFormatter::Value> MessageFormatter::FormatByRule(const int64_t number, const std::string& rule) {
    const std::string name = "%" + rule;
    std::optional<Value> result;

    if (m_language.FindText("language/numberRules/" + name)) {
        icu::UnicodeString text;
        icu::FieldPosition position;
        UErrorCode status{U_ZERO_ERROR};

        if (!m_rule_format) {
            UParseError error;
            auto format = std::make_unique<icu::RuleBasedNumberFormat>(
                icu::UnicodeString::fromUTF8(m_language.GetNumberRules()), m_locale, error, status);

            MessageFormatter_Check(status);

            m_rule_format = std::move(format);
        }

        m_rule_format->format(number, icu::UnicodeString::fromUTF8(name), text, position, status);

        MessageFormatter_Check(status);

        result = MessageFormatter_ToUtf8(text);

    } else if (m_fallback) {
        result = m_fallback->FormatByRule(number, rule);
    }

    return result;
}

/* What a name with this suffix shows of an argument, nothing if the suffix does not fit the type.
 */
std::optional<MessageFormatter::Value> MessageFormatter::FindValue(const MessageArgument& argument,
                                                                   const std::string& suffix) {
    static constexpr std::string_view Serial{"serial_"};
    static constexpr std::string_view Color{"color_"};
    std::optional<Value> result;

    if (suffix == "gender") {
        const std::string gender = GetGender(argument);

        if (!gender.empty()) {
            result = gender;
        }

    } else {
        switch (argument.type) {
            case MESSAGE_ARGUMENT_INTEGER: {
                const int64_t number = std::get<int64_t>(argument.value);

                if (suffix.empty()) {
                    result = number;

                } else {
                    result = FormatByRule(number, suffix);
                }
            } break;

            case MESSAGE_ARGUMENT_INDEX: {
                const int64_t number = std::get<int64_t>(argument.value);

                if (suffix.empty()) {
                    result = std::to_string(number);

                } else {
                    result = FormatByRule(number, suffix);
                }
            } break;

            case MESSAGE_ARGUMENT_TEXT: {
                if (suffix.empty()) {
                    result = std::get<std::string>(argument.value);
                }
            } break;

            case MESSAGE_ARGUMENT_NOUN: {
                result = GetNoun(std::get<std::string>(argument.value), suffix);
            } break;

            case MESSAGE_ARGUMENT_UNIT: {
                const MessageUnit& unit = std::get<MessageUnit>(argument.value);

                if (suffix.empty()) {
                    result = GetUnitName(unit);

                } else if (suffix == "type") {
                    result = GetNoun(unit.noun, std::string());

                } else if (suffix == "serial") {
                    result = std::to_string(unit.serial);

                } else if (suffix == "mark") {
                    result = MessageFormatter_GetRomanNumeral(unit.mark);

                } else if (suffix == "named") {
                    result = unit.name.empty() ? "no" : "yes";

                } else if (suffix.starts_with(Serial)) {
                    result = FormatByRule(unit.serial, suffix.substr(Serial.size()));

                } else {
                    result = GetNoun(unit.noun, suffix);
                }
            } break;

            case MESSAGE_ARGUMENT_TEAM: {
                if (m_get_team) {
                    const MessageTeam team = m_get_team(std::get<int64_t>(argument.value));

                    if (suffix == "named") {
                        result = team.name.empty() ? "no" : "yes";

                    } else if (suffix == "color") {
                        result = GetNoun(team.color, std::string());

                    } else if (suffix.starts_with(Color)) {
                        result =
                            FindValue({argument.name, MESSAGE_ARGUMENT_NOUN, team.color}, suffix.substr(Color.size()));

                    } else if (team.name.empty()) {
                        result = GetNoun(team.noun, suffix);

                    } else {
                        result = suffix.empty() ? team.name : std::string();
                    }
                }
            } break;

            case MESSAGE_ARGUMENT_POINT: {
                if (suffix.empty()) {
                    const Point point = std::get<Point>(argument.value);

                    result = std::format("{},{}", point.x + 1, point.y + 1);
                }
            } break;

            case MESSAGE_ARGUMENT_LIST: {
                const std::vector<Message>& items = std::get<std::vector<Message>>(argument.value);

                if (suffix.empty()) {
                    result = JoinList(items);

                } else if (suffix == "count") {
                    result = static_cast<int64_t>(items.size());

                } else if (suffix == "lines") {
                    result = JoinLines(items);
                }
            } break;
        }
    }

    return result;
}

MessageFormatter::Value MessageFormatter::GetValue(const Name& name, const Message& message) {
    std::optional<Value> result;

    for (const MessageArgument& argument : message.GetArguments()) {
        if (!result && argument.name == name.argument) {
            result = FindValue(argument, name.suffix);
        }
    }

    if (!result || (name.is_capital && !std::holds_alternative<std::string>(*result))) {
        throw std::runtime_error(std::format("there is nothing for {{{}}}", name.text));
    }

    if (name.is_capital) {
        result = Capitalize(std::get<std::string>(*result));
    }

    return std::move(*result);
}

/* The number as the language writes it. No language groups or changes the digits below 1,000.
 */
std::string MessageFormatter::FormatNumber(const int64_t number) const {
    return (number >= 0 && number < 1000) ? std::to_string(number)
                                          : MessageFormatter_FormatInteger(m_number_format, number);
}

std::string MessageFormatter::FormatNumber(const int64_t number, const int32_t width,
                                           const text_width_func get_width) const {
    std::string result = FormatNumber(number);
    int32_t result_width = get_width(result.c_str());

    for (const MessageFormatter* formatter = this; formatter; formatter = formatter->m_fallback.get()) {
        for (const auto* const format : {&formatter->m_compact_format, &formatter->m_rounded_format}) {
            if (result_width > width) {
                const std::string text = MessageFormatter_FormatInteger(*format, number);
                const int32_t text_width = get_width(text.c_str());

                if (text_width < result_width) {
                    result = text;
                    result_width = text_width;
                }
            }
        }
    }

    return result;
}

std::string MessageFormatter::JoinPieces(const Pattern& pattern, const std::vector<Value>& values) const {
    std::string result;

    for (const Piece& piece : pattern.pieces) {
        result += piece.text;

        if (piece.name >= 0) {
            const Value& value = values[piece.name];

            if (std::holds_alternative<int64_t>(value)) {
                result += FormatNumber(std::get<int64_t>(value));

            } else {
                result += std::get<std::string>(value);
            }
        }
    }

    return result;
}

std::string MessageFormatter::FormatWithIcu(const Pattern& pattern, const std::vector<Value>& values) const {
    std::vector<icu::Formattable> arguments;
    icu::UnicodeString result;
    UErrorCode status{U_ZERO_ERROR};

    arguments.reserve(pattern.icu_names.size());

    for (const Value& value : values) {
        if (std::holds_alternative<int64_t>(value)) {
            const int64_t number = std::get<int64_t>(value);

            arguments.emplace_back(number);
            arguments.emplace_back(icu::UnicodeString::fromUTF8(FormatNumber(number)));

        } else {
            const icu::UnicodeString text = icu::UnicodeString::fromUTF8(std::get<std::string>(value));

            arguments.emplace_back(text);
            arguments.emplace_back(text);
        }
    }

    pattern.format->format(pattern.icu_names.data(), arguments.data(), static_cast<int32_t>(arguments.size()), result,
                           status);

    MessageFormatter_Check(status);

    return MessageFormatter_ToUtf8(result);
}

std::string MessageFormatter::Format(const Message& message) {
    const uint32_t key = message.GetKey();
    const std::string* const text = FindMessage(key);
    std::string result;

    if (m_fallback && (!text || text->empty())) {
        result = m_fallback->Format(message);

    } else {
        try {
            const Pattern& pattern = GetPattern(key);
            std::vector<Value> values;

            values.reserve(pattern.names.size());

            for (const Name& name : pattern.names) {
                values.push_back(GetValue(name, message));
            }

            result = pattern.format ? FormatWithIcu(pattern, values) : JoinPieces(pattern, values);

        } catch (const std::exception& e) {
            Report(std::format("message {:04x}: {}", key, e.what()));

            result = std::format("<format error {:04x}>", key);
        }
    }

    return result;
}
