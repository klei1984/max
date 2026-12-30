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

#include "message.hpp"

#include "smartfile.hpp"

static MessageArgument Message_LoadArgument(SmartFileReader& file);

/* Reads an argument as Message::FileSave() writes it.
 */
MessageArgument Message_LoadArgument(SmartFileReader& file) {
    MessageArgument result{};

    file.Read(result.name);
    file.Read(result.type);

    switch (result.type) {
        case MESSAGE_ARGUMENT_INTEGER:
        case MESSAGE_ARGUMENT_INDEX: {
            int64_t number{0};

            file.Read(number);

            result.value = number;
        } break;

        case MESSAGE_ARGUMENT_TEXT:
        case MESSAGE_ARGUMENT_NOUN: {
            std::string text;

            file.Read(text);

            result.value = text;
        } break;

        case MESSAGE_ARGUMENT_UNIT: {
            MessageUnit unit{};

            file.Read(unit.noun);
            file.Read(unit.serial);
            file.Read(unit.mark);
            file.Read(unit.name);

            result.value = unit;
        } break;

        case MESSAGE_ARGUMENT_TEAM: {
            uint8_t team{0};

            file.Read(team);

            result.value = static_cast<int64_t>(team);
        } break;

        case MESSAGE_ARGUMENT_POINT: {
            Point point;

            file.Read(point);

            result.value = point;
        } break;

        case MESSAGE_ARGUMENT_LIST: {
            std::vector<Message> items;

            for (uint32_t count = file.ReadObjectCount(); count > 0; --count) {
                items.emplace_back(file);
            }

            result.value = items;
        } break;
    }

    return result;
}

Message::Message(const uint32_t key) : m_key(key) {}

Message::Message(const std::string& text) : m_key(Message_TextKey) { AddText("text", text); }

Message::Message(const std::vector<Message>& lines) : m_key(Message_LinesKey) { AddList("messages", lines); }

Message::Message(SmartFileReader& file) : m_key(Message_TextKey) {
    if (file.GetFormat() == SmartFileFormat::V70) {
        uint16_t length{0};

        file.Read(length);

        std::string text(length, '\0');

        file.Read(text.data(), length);

        AddText("text", text.c_str());

    } else {
        uint16_t key{0};
        uint8_t count{0};

        file.Read(key);
        file.Read(count);

        m_key = key;

        for (; count > 0; --count) {
            m_arguments.push_back(Message_LoadArgument(file));
        }
    }
}

void Message::FileSave(SmartFileWriter& file) const {
    file.Write(static_cast<uint16_t>(m_key));
    file.Write(static_cast<uint8_t>(m_arguments.size()));

    for (const MessageArgument& argument : m_arguments) {
        file.Write(argument.name);
        file.Write(argument.type);

        switch (argument.type) {
            case MESSAGE_ARGUMENT_INTEGER:
            case MESSAGE_ARGUMENT_INDEX: {
                file.Write(std::get<int64_t>(argument.value));
            } break;

            case MESSAGE_ARGUMENT_TEXT:
            case MESSAGE_ARGUMENT_NOUN: {
                file.Write(std::get<std::string>(argument.value));
            } break;

            case MESSAGE_ARGUMENT_UNIT: {
                const MessageUnit& unit = std::get<MessageUnit>(argument.value);

                file.Write(unit.noun);
                file.Write(unit.serial);
                file.Write(unit.mark);
                file.Write(unit.name);
            } break;

            case MESSAGE_ARGUMENT_TEAM: {
                file.Write(static_cast<uint8_t>(std::get<int64_t>(argument.value)));
            } break;

            case MESSAGE_ARGUMENT_POINT: {
                file.Write(std::get<Point>(argument.value));
            } break;

            case MESSAGE_ARGUMENT_LIST: {
                const std::vector<Message>& items = std::get<std::vector<Message>>(argument.value);

                file.WriteObjectCount(items.size());

                for (const Message& item : items) {
                    item.FileSave(file);
                }
            } break;
        }
    }
}

Message& Message::AddInteger(const std::string& name, const int64_t number) {
    m_arguments.push_back({name, MESSAGE_ARGUMENT_INTEGER, number});

    return *this;
}

Message& Message::AddIndex(const std::string& name, const int64_t number) {
    m_arguments.push_back({name, MESSAGE_ARGUMENT_INDEX, number});

    return *this;
}

Message& Message::AddText(const std::string& name, const std::string& text) {
    m_arguments.push_back({name, MESSAGE_ARGUMENT_TEXT, text});

    return *this;
}

Message& Message::AddNoun(const std::string& name, const std::string& noun) {
    m_arguments.push_back({name, MESSAGE_ARGUMENT_NOUN, noun});

    return *this;
}

Message& Message::AddUnit(const std::string& name, const MessageUnit& unit) {
    m_arguments.push_back({name, MESSAGE_ARGUMENT_UNIT, unit});

    return *this;
}

Message& Message::AddTeam(const std::string& name, const uint8_t team) {
    m_arguments.push_back({name, MESSAGE_ARGUMENT_TEAM, static_cast<int64_t>(team)});

    return *this;
}

Message& Message::AddPoint(const std::string& name, const Point point) {
    m_arguments.push_back({name, MESSAGE_ARGUMENT_POINT, point});

    return *this;
}

Message& Message::AddList(const std::string& name, const std::vector<Message>& items) {
    m_arguments.push_back({name, MESSAGE_ARGUMENT_LIST, items});

    return *this;
}

uint32_t Message::GetKey() const { return m_key; }

const std::vector<MessageArgument>& Message::GetArguments() const { return m_arguments; }

std::string Message_GetRomanNumeral(uint16_t number) {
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
