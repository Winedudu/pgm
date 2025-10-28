#pragma once
#include "pgm/pgm_index.hpp"
#include <vector>
#include <algorithm>
#include <iostream>

namespace pgm {

    /*
     BufferedPGMIndex
     - 维护一个全局 buffer。
     - 插入：直接 push_back（O(1)）。
     - contains：先在 buffer 查（线性扫描），再查主数据。
     - flush：将 buffer 排序，与 data merge，重建 PGM。
    */

    template<typename K, size_t Epsilon = 64>
    class BufferedPGMIndex {
    private:
        std::vector<K> data;             // 主数据区，已排序
        std::vector<K> buffer;           // 缓冲区（无序）
        PGMIndex<K, Epsilon> index;      // PGM 索引建立在 data 上
        size_t buffer_capacity;          // 缓冲区最大容量

    public:
        explicit BufferedPGMIndex(size_t buffer_cap = 1024)
            : buffer_capacity(buffer_cap) {
        }

        explicit BufferedPGMIndex(const std::vector<K>& input, size_t buffer_cap = 1024)
            : buffer_capacity(buffer_cap) {
            data = input;
            std::sort(data.begin(), data.end());
            index = PGMIndex<K, Epsilon>(data);
        }

        void insert(const K& key) {
            buffer.push_back(key);
            if (buffer.size() >= buffer_capacity)
                flush();
        }

        bool contains(const K& key) const {
            // 1) 查 buffer（线性扫描）
            for (const auto& v : buffer) {
                if (v == key) return true;
            }

            // 2) 查主数据
            if (data.empty()) return false;
            auto range = index.search(key);
            auto lo = data.begin() + range.lo;
            auto hi = data.begin() + range.hi;
            auto it = std::lower_bound(lo, hi, key);
            return (it != data.end() && *it == key);
        }

        void flush() {
            if (buffer.empty()) return;
            std::sort(buffer.begin(), buffer.end());
            std::vector<K> merged;
            merged.reserve(data.size() + buffer.size());
            std::merge(data.begin(), data.end(),
                buffer.begin(), buffer.end(),
                std::back_inserter(merged));
            data.swap(merged);
            buffer.clear();
            index = PGMIndex<K, Epsilon>(data);
        }

        size_t size() const { return data.size() + buffer.size(); }
        size_t dataSize() const { return data.size(); }
        size_t bufferSize() const { return buffer.size(); }
        size_t capacity() const { return buffer_capacity; }
    };

} // namespace pgm