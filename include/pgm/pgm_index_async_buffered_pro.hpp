#pragma once
#include "pgm/pgm_index_dynamic.hpp"
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <memory>
#include <algorithm>
#include <atomic>

namespace pgm {

    template<typename K, typename V = K, size_t Epsilon = 64>
    class BufferedPGMIndexIncremental {
    public:
        explicit BufferedPGMIndexIncremental(size_t buffer_cap = 65536)
            : buffer_capacity_(buffer_cap), stop_worker_(false)
        {
            active_buffer_.reserve(buffer_capacity_);
            worker_ = std::thread([this]() { worker_loop(); });
        }

        ~BufferedPGMIndexIncremental() {
            stop_worker_ = true;
            cv_.notify_all();
            if (worker_.joinable()) worker_.join();
            flush_all();
        }

        // 插入
        void insert(const K& key) {
            std::lock_guard<std::mutex> lg(active_mutex_);
            active_buffer_.push_back(key);
            if (active_buffer_.size() >= buffer_capacity_) {
                enqueue_flush();
            }
        }

        // 查询
        bool contains(const K& key) {
            // 1. active buffer
            {
                std::lock_guard<std::mutex> lg(active_mutex_);
                if (std::find(active_buffer_.begin(), active_buffer_.end(), key) != active_buffer_.end())
                    return true;
            }
            // 2. pending segments
            {
                std::lock_guard<std::mutex> lg(pending_mutex_);
                for (auto& seg : pending_segments_) {
                    if (std::binary_search(seg->begin(), seg->end(), key))
                        return true;
                }
            }
            // 3. main PGM
            {
                std::lock_guard<std::mutex> lg(data_mutex_);
                if (data_.empty()) return false;
                auto range = index_.search(key);
                auto lo = data_.begin() + range.lo;
                auto hi = data_.begin() + range.hi;
                auto it = std::lower_bound(lo, hi, key);
                return it != data_.end() && *it == key;
            }
        }

        // flush active buffer + 等待 pending 合并
        void flush_all() {
            // flush active buffer
            {
                std::lock_guard<std::mutex> lg(active_mutex_);
                if (!active_buffer_.empty())
                    enqueue_flush();
            }
            // 等待 pending 完成
            while (true) {
                std::lock_guard<std::mutex> lg(pending_mutex_);
                if (pending_segments_.empty()) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }

    private:
        size_t buffer_capacity_;
        std::vector<K> active_buffer_;
        std::mutex active_mutex_;

        std::deque<std::shared_ptr<std::vector<K>>> pending_segments_;
        std::mutex pending_mutex_;

        std::vector<K> data_;
        pgm::PGMIndex<K, Epsilon> index_;
        std::mutex data_mutex_;

        std::thread worker_;
        std::mutex cv_mutex_;
        std::condition_variable cv_;
        std::atomic<bool> stop_worker_;

        void enqueue_flush() {
            auto seg = std::make_shared<std::vector<K>>();
            seg->swap(active_buffer_);
            active_buffer_.reserve(buffer_capacity_);
            std::sort(seg->begin(), seg->end());

            {
                std::lock_guard<std::mutex> lg(pending_mutex_);
                pending_segments_.push_back(seg);
            }
            cv_.notify_one();
        }

        void worker_loop() {
            while (!stop_worker_) {
                std::shared_ptr<std::vector<K>> seg;
                {
                    std::unique_lock<std::mutex> lk(cv_mutex_);
                    cv_.wait(lk, [this]() { return stop_worker_ || !pending_segments_.empty(); });
                    if (stop_worker_) break;
                }

                {
                    std::lock_guard<std::mutex> lg(pending_mutex_);
                    if (!pending_segments_.empty()) {
                        seg = pending_segments_.front();
                        pending_segments_.pop_front();
                    }
                }

                if (seg && !seg->empty()) {
                    // 增量 merge：小段与主索引 merge
                    std::unique_lock<std::mutex> wl(data_mutex_);
                    std::vector<K> merged;
                    merged.reserve(data_.size() + seg->size());
                    std::merge(data_.begin(), data_.end(), seg->begin(), seg->end(), std::back_inserter(merged));
                    data_.swap(merged);
                    index_ = PGMIndex<K, Epsilon>(data_);
                }
            }

            // drain remaining
            while (true) {
                std::shared_ptr<std::vector<K>> seg;
                {
                    std::lock_guard<std::mutex> lg(pending_mutex_);
                    if (pending_segments_.empty()) break;
                    seg = pending_segments_.front();
                    pending_segments_.pop_front();
                }
                if (seg && !seg->empty()) {
                    std::unique_lock<std::mutex> wl(data_mutex_);
                    std::vector<K> merged;
                    merged.reserve(data_.size() + seg->size());
                    std::merge(data_.begin(), data_.end(), seg->begin(), seg->end(), std::back_inserter(merged));
                    data_.swap(merged);
                    index_ = PGMIndex<K, Epsilon>(data_);
                }
            }
        }
    };

} // namespace pgm
