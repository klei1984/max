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

Message::Message(const uint32_t key) : m_key(key) {}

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
