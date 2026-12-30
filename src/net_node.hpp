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

#ifndef NET_NODE_HPP
#define NET_NODE_HPP

#include <string>
#include <vector>

#include "net_address.hpp"

struct NetNode {
    uint16_t entity_id;
    NetAddress address;
    std::string name;
    bool is_host;
};

class NetNodeArray {
    std::vector<NetNode> nodes;

public:
    void Add(const NetNode& node) {
        NetNode* node_address;

        node_address = Find(node.address);
        if (node_address) {
            *node_address = node;
        } else {
            node_address = Find(node.entity_id);
            if (node_address) {
                *node_address = node;
            } else {
                nodes.push_back(node);
            }
        }
    }

    NetNode* Find(uint16_t entity_id) {
        for (NetNode& node : nodes) {
            if (node.entity_id == entity_id) {
                return &node;
            }
        }

        return nullptr;
    }

    NetNode* Find(const NetAddress& address) {
        for (NetNode& node : nodes) {
            if (node.address == address) {
                return &node;
            }
        }

        return nullptr;
    }

    NetNode* operator[](uint16_t position) { return nodes.size() > position ? &nodes[position] : nullptr; }

    void Clear() { nodes.clear(); }

    void Remove(uint16_t entity_id) {
        for (size_t i = 0; i < nodes.size(); ++i) {
            if (nodes[i].entity_id == entity_id) {
                nodes.erase(nodes.begin() + i);
                break;
            }
        }
    }

    uint32_t GetCount() const { return static_cast<uint32_t>(nodes.size()); }
};

#endif /* NET_NODE_HPP */
