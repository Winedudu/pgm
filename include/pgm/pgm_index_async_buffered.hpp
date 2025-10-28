#pragma once
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <algorithm>
#include <atomic>
#include "pgm/pgm_index_dynamic.hpp"

// C++11/14 兼容版本
namespace pgm {

    template<typename Key, typename Value = Key>
    class BufferedPGMIndex {
    public:
        explicit BufferedPGMIndex(size_t buffer_cap,
            bool sort_on_flush = false)
            : buffer_cap_(buffer_cap),
            sort_on_flush_(sort_on_flush),
            stop_(false),
            processing_(false),
            committed_(0) {
            active_.reserve(buffer_cap_);
            worker_ = std::thread(&BufferedPGMIndex::worker_loop, this);
        }

        ~BufferedPGMIndex() {
            // 把前台残留批次入队并等待后台吃完
            flush_all();
            // 结束后台线程
            {
                std::lock_guard<std::mutex> lk(q_mtx_);
                stop_ = true;
            }
            q_cv_.notify_one();
            if (worker_.joinable()) worker_.join();
        }

        // 插入：只锁 active_，满了就把一批 move 入队，由后台异步处理
        void insert(const Key& key) {
            std::lock_guard<std::mutex> lg(active_mtx_);
            active_.push_back(key);
            if (active_.size() >= buffer_cap_) {
                enqueue_batch_unlocked_(); // 已持有 active_mtx_
            }
        }

        // 查询：先 try_lock 扫 active_（拿不到锁就跳过），再查 pgm_
        bool contains(const Key& key) {
            if (active_mtx_.try_lock()) {
                for (size_t i = 0; i < active_.size(); ++i)
                    if (active_[i] == key) { active_mtx_.unlock(); return true; }
                active_mtx_.unlock();
            }
            std::lock_guard<std::mutex> lg(index_mtx_);
            return pgm_.find(key) != pgm_.end();
        }

        // 把前台残留批次入队，并等待队列清空且后台不在处理
        void flush_all() {
            {
                std::lock_guard<std::mutex> lg(active_mtx_);
                if (!active_.empty()) enqueue_batch_unlocked_();
            }
            std::unique_lock<std::mutex> lk(q_mtx_);
            drain_cv_.wait(lk, [this]() {
                return queue_.empty() && !processing_;
                });
        }

        // 给基准用：已“提交”的可见条数（后台批次 flush 到 pgm_ 的总量）
        size_t committed() const {
            return committed_.load(std::memory_order_acquire);
        }

    private:
        // === 前台缓冲 ===
        size_t buffer_cap_;
        bool   sort_on_flush_;
        std::vector<Key> active_;
        std::mutex active_mtx_;

        // === 后台任务队列 ===
        std::deque<std::vector<Key> > queue_;
        std::mutex q_mtx_;
        std::condition_variable q_cv_;
        std::condition_variable drain_cv_;
        std::atomic<bool> stop_;
        bool processing_;
        std::thread worker_;

        // === 动态 PGM 索引 + 互斥 ===
        pgm::DynamicPGMIndex<Key, Value> pgm_;
        std::mutex index_mtx_;

        // === 可见计数：已 flush 到 pgm_ 的元素个数 ===
        std::atomic<size_t> committed_;

        // 将 active_ move 成一个批次放进队列（调用前已持有 active_mtx_）
        void enqueue_batch_unlocked_() {
            std::vector<Key> batch;
            batch.swap(active_);             // 清空 active_
            active_.reserve(buffer_cap_);
            {
                std::lock_guard<std::mutex> lk(q_mtx_);
                queue_.push_back(std::move(batch));
            }
            q_cv_.notify_one();
        }

        // 后台线程：不断取批次，必要时排序，然后持锁批量插入 pgm_
        void worker_loop() {
            for (;;) {
                std::vector<Key> batch;
                {
                    std::unique_lock<std::mutex> lk(q_mtx_);
                    q_cv_.wait(lk, [this] {
                        return stop_.load() || !queue_.empty();
                        });
                    if (stop_.load() && queue_.empty()) break;
                    processing_ = true;
                    batch = std::move(queue_.front());
                    queue_.pop_front();
                }

                if (!batch.empty()) {
                    if (sort_on_flush_) std::sort(batch.begin(), batch.end());
                    {
                        std::lock_guard<std::mutex> lk(index_mtx_);
                        for (size_t i = 0; i < batch.size(); ++i) {
                            pgm_.insert_or_assign(batch[i], batch[i]);
                        }
                        // 批次已提交：更新可见计数
                        committed_.fetch_add(batch.size(), std::memory_order_release);
                    }
                }

                {
                    std::lock_guard<std::mutex> lk(q_mtx_);
                    processing_ = false;
                    if (queue_.empty()) {
                        drain_cv_.notify_all();
                    }
                }
            }
            // 线程退出前兜底通知
            std::lock_guard<std::mutex> lk(q_mtx_);
            processing_ = false;
            drain_cv_.notify_all();
        }
    };

} // namespace pgm
