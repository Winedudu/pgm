#pragma once

#include "pgm_index.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <vector>

namespace pgm {

/**
 * @brief 基于局部重建思想的动态 PGM Index 示例实现。
 *
 * 该类通过为每个段维护独立的数据副本与插入缓冲区，
 * 在插入达到阈值时仅重建受影响的段，而不是重新构建全局索引。
 *
 * @tparam Key                 键类型，要求可比较且支持拷贝
 * @tparam Epsilon             段内 PGMIndex 的误差参数
 * @tparam DirectoryEpsilon    段目录（顶层索引）的误差参数
 */
template<typename Key,
         std::size_t Epsilon = 16,
         std::size_t DirectoryEpsilon = 4>
class LocalRebuildDynamicPGM {
    struct Segment {
        std::vector<Key> keys;      ///< 段内已持久化的有序数据
        std::vector<Key> buffer;    ///< 等待合并的插入缓冲
        PGMIndex<Key, Epsilon> pgm; ///< 段内 PGM 模型

        [[nodiscard]] bool empty() const noexcept { return keys.empty() && buffer.empty(); }

        [[nodiscard]] const Key &min_key() const noexcept { return keys.front(); }

        [[nodiscard]] const Key &max_key() const noexcept { return keys.back(); }

        void rebuild_pgm() {
            if (keys.empty()) {
                pgm = PGMIndex<Key, Epsilon>();
            } else {
                pgm = PGMIndex<Key, Epsilon>(keys.begin(), keys.end());
            }
        }
    };

public:
    using key_type = Key;
    using size_type = std::size_t;

    /**
     * @brief 构造一个空的动态索引。
     *
     * @param max_segment_size  单个段允许的最大元素数量，超过后会自动分裂
     * @param buffer_threshold  触发局部重建的缓冲区阈值
     */
    explicit LocalRebuildDynamicPGM(size_type max_segment_size = 1024,
                                    size_type buffer_threshold = 64)
        : max_segment_size_(std::max<size_type>(1, max_segment_size)),
          buffer_threshold_(std::max<size_type>(1, buffer_threshold)) {}

    /**
     * @brief 以已排序的数据批量构建索引。
     *
     * @tparam RandomIt 随机访问迭代器类型
     * @param first, last 指向有序数据的区间
     */
    template<typename RandomIt>
    LocalRebuildDynamicPGM(RandomIt first, RandomIt last,
                           size_type max_segment_size = 1024,
                           size_type buffer_threshold = 64)
        : LocalRebuildDynamicPGM(max_segment_size, buffer_threshold) {
        bulk_load(first, last);
    }

    /**
     * @brief 以已排序的数据批量构建索引。
     *
     * 该函数会按照段大小切分数据，并为每个段建立独立的 PGM 模型。
     */
    template<typename RandomIt>
    void bulk_load(RandomIt first, RandomIt last) {
        segments_.clear();
        directory_keys_.clear();
        directory_index_ = DirectoryIndex();

        std::vector<Key> chunk;
        chunk.reserve(max_segment_size_);
        for (auto it = first; it != last; ++it) {
            chunk.push_back(*it);
            if (chunk.size() == max_segment_size_) {
                append_segment(std::move(chunk));
                chunk.clear();
                chunk.reserve(max_segment_size_);
            }
        }
        if (!chunk.empty()) {
            append_segment(std::move(chunk));
        }
        rebuild_directory_index();
    }

    /**
     * @brief 插入一个键。
     *
     * 插入操作只会修改所在段的缓冲区；当缓冲区大小达到阈值时会触发局部重建。
     */
    void insert(const Key &key) {
        if (segments_.empty()) {
            append_segment(std::vector<Key>{key});
            rebuild_directory_index();
            return;
        }

        auto idx = locate_segment(key);
        auto &segment = segments_[idx];
        segment.buffer.push_back(key);

        if (segment.buffer.size() >= buffer_threshold_) {
            rebuild_segment(idx);
        }
    }

    /**
     * @brief 判断索引中是否包含给定键。
     */
    [[nodiscard]] bool contains(const Key &key) const {
        if (segments_.empty())
            return false;

        auto idx = locate_segment(key);
        const auto &segment = segments_[idx];

        if (std::find(segment.buffer.begin(), segment.buffer.end(), key) != segment.buffer.end())
            return true;

        if (segment.keys.empty())
            return false;

        auto approx = segment.pgm.search(key);
        auto lo = std::min(approx.lo, segment.keys.size());
        auto hi = std::min(approx.hi, segment.keys.size());
        auto it = std::lower_bound(segment.keys.begin() + lo, segment.keys.begin() + hi, key);
        return it != segment.keys.begin() + hi && *it == key;
    }

    /**
     * @brief 返回索引中元素的近似数量（不含缓冲区元素）。
     *
     * 注意：为了简单起见，缓冲区内的元素不会计入该值。
     */
    [[nodiscard]] size_type size() const {
        size_type total = 0;
        for (const auto &segment : segments_)
            total += segment.keys.size();
        return total;
    }

    /**
     * @brief 强制刷新所有段，将缓冲区数据写回并重新建模。
     *
     * 在批量插入后调用，可获得较好的查询性能。
     */
    void flush() {
        for (size_type i = 0; i < segments_.size(); ++i)
            rebuild_segment(i);
    }

private:
    using DirectoryIndex = PGMIndex<Key, DirectoryEpsilon>;

    size_type max_segment_size_;
    size_type buffer_threshold_;
    std::vector<Segment> segments_;
    std::vector<Key> directory_keys_; ///< 各段最小键，用于顶层索引
    DirectoryIndex directory_index_;

    void append_segment(std::vector<Key> &&keys) {
        if (keys.empty())
            return;
        Segment seg;
        seg.keys = std::move(keys);
        seg.buffer.clear();
        seg.rebuild_pgm();
        directory_keys_.push_back(seg.keys.front());
        segments_.push_back(std::move(seg));
    }

    [[nodiscard]] size_type locate_segment(const Key &key) const {
        if (segments_.size() <= 1)
            return 0;

        // 当段数量较少时直接二分查找即可
        if (segments_.size() < 8) {
            auto it = std::upper_bound(directory_keys_.begin(), directory_keys_.end(), key);
            if (it == directory_keys_.begin())
                return 0;
            if (it == directory_keys_.end())
                return segments_.size() - 1;
            return static_cast<size_type>(std::distance(directory_keys_.begin(), it - 1));
        }

        // 使用顶层 PGM 进行段定位，随后做窄范围二分查找
        auto approx = directory_index_.search(key);
        auto lo = std::min(approx.lo, directory_keys_.size());
        auto hi = std::min(approx.hi + 1, directory_keys_.size());
        auto it = std::upper_bound(directory_keys_.begin() + lo, directory_keys_.begin() + hi, key);
        if (it == directory_keys_.begin() + lo) {
            return lo == 0 ? 0 : lo - 1;
        }
        if (it == directory_keys_.begin() + hi)
            return hi == 0 ? 0 : hi - 1;
        return static_cast<size_type>(std::distance(directory_keys_.begin(), it - 1));
    }

    void rebuild_directory_index() {
        directory_keys_.clear();
        directory_keys_.reserve(segments_.size());
        for (const auto &segment : segments_) {
            if (!segment.keys.empty())
                directory_keys_.push_back(segment.keys.front());
        }

        if (directory_keys_.empty()) {
            directory_index_ = DirectoryIndex();
        } else {
            directory_index_ = DirectoryIndex(directory_keys_.begin(), directory_keys_.end());
        }
    }

    void rebuild_segment(size_type idx) {
        if (idx >= segments_.size())
            return;

        auto &segment = segments_[idx];
        if (segment.buffer.empty())
            return;

        std::sort(segment.buffer.begin(), segment.buffer.end());
        std::vector<Key> merged;
        merged.reserve(segment.keys.size() + segment.buffer.size());
        std::merge(segment.keys.begin(), segment.keys.end(),
                   segment.buffer.begin(), segment.buffer.end(),
                   std::back_inserter(merged));

        segment.keys.swap(merged);
        segment.buffer.clear();
        segment.rebuild_pgm();

        if (segment.keys.size() > max_segment_size_)
            split_segment(idx);

        rebuild_directory_index();
    }

    void split_segment(size_type idx) {
        auto &segment = segments_[idx];
        if (segment.keys.size() <= max_segment_size_)
            return;

        const auto mid = segment.keys.begin() + segment.keys.size() / 2;
        std::vector<Key> right(mid, segment.keys.end());
        segment.keys.erase(mid, segment.keys.end());
        segment.rebuild_pgm();

        Segment new_segment;
        new_segment.keys = std::move(right);
        new_segment.buffer.clear();
        new_segment.rebuild_pgm();

        segments_.insert(segments_.begin() + idx + 1, std::move(new_segment));
    }
};

} // namespace pgm

