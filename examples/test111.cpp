#include <iostream>
#include <vector>
#include <random>
#include <chrono>
#include <fstream>
#include <algorithm>
#include <thread>
#include <atomic>
#include <mutex>

#include "pgm/pgm_index_dynamic.hpp"
#include "pgm/pgm_index_async_buffered.hpp"  // 上面的头文件

using namespace std;
using namespace std::chrono;

vector<int> generate_data(size_t n, int max_val = 1e9) {
    mt19937 rng(42);
    uniform_int_distribution<int> dist(0, max_val);
    vector<int> data(n);
    for (size_t i = 0; i < n; i++) data[i] = dist(rng);
    return data;
}

int main() {
    const size_t N = 10'000'000;   // 插入总数
    const size_t Q = 2'000'000;    // 查询上限（查询线程可能提前结束）
    vector<int> keys = generate_data(N);

    ofstream fout("benchmark_concurrent_fair.csv");
    fout << "Type,BufferSize,Mode,InsertM_per_s,QueryQPS,Inserts,Queries,Hits\n";

    // ========= 基线：DynamicPGM（并发安全封装 + 命中只从已插入前缀抽样） =========
    {
        pgm::DynamicPGMIndex<int, int> dpgm;
        mutex m;
        atomic<bool> start(false), done(false);
        atomic<size_t> ins_cnt(0), qry_cnt(0), hits(0);

        thread inserter([&] {
            while (!start.load()) this_thread::yield();
            auto t0 = high_resolution_clock::now();
            for (size_t i = 0; i < N; ++i) {
                {
                    lock_guard<mutex> lg(m);
                    dpgm.insert_or_assign(keys[i], keys[i]);
                }
                ins_cnt.fetch_add(1, memory_order_relaxed);
            }
            auto t1 = high_resolution_clock::now();
            double s = duration<double>(t1 - t0).count();
            cout << "[Dynamic] InsertM/s=" << (double)N / 1e6 / s << "\n";
            done.store(true);
            });

        thread querier([&] {
            mt19937 rng(123);
            while (!start.load()) this_thread::yield();
            size_t local_q = 0;
            auto t0 = high_resolution_clock::now();
            while (!done.load() && local_q < Q) {
                bool want_hit = (local_q & 1) == 0; // 一半命中
                int x;
                size_t vis = ins_cnt.load(memory_order_acquire); // 已插入前缀
                if (want_hit && vis > 0) {
                    x = keys[local_q % vis];
                }
                else {
                    x = keys[local_q % keys.size()] + 123456789; // miss
                }
                {
                    lock_guard<mutex> lg(m);
                    if (dpgm.find(x) != dpgm.end()) hits.fetch_add(1, memory_order_relaxed);
                }
                qry_cnt.fetch_add(1, memory_order_relaxed);
                ++local_q;
            }
            auto t1 = high_resolution_clock::now();
            double s = duration<double>(t1 - t0).count();
            cout << "[Dynamic] QueryQPS=" << (double)local_q / s << "\n";
            });

        auto t0 = high_resolution_clock::now();
        start.store(true);
        inserter.join();
        auto t1 = high_resolution_clock::now();
        done.store(true);
        querier.join();

        double insert_s = duration<double>(t1 - t0).count();
        double insert_mps = (double)ins_cnt.load() / 1e6 / insert_s;
        double qps = (double)qry_cnt.load() / insert_s;

        fout << "DynamicPGM,0,Concurrent," << insert_mps << "," << qps << ","
            << ins_cnt.load() << "," << qry_cnt.load() << "," << hits.load() << "\n";
    }

    // ========= BufferedPGMIndex：异步 flush（命中从 committed() 前缀抽样） =========
    {
        vector<size_t> buffer_sizes = { 16'384, 65'536, 262'144, 1'000'000 };

        for (size_t B : buffer_sizes) {
            cout << "\n[Buffered] B=" << B << "\n";
            pgm::BufferedPGMIndex<int> bpgm(B /*, sort_on_flush = false*/);

            atomic<bool> start(false), done(false);
            atomic<size_t> ins_cnt(0), qry_cnt(0), hits(0);

            thread inserter([&] {
                while (!start.load()) this_thread::yield();
                auto t0 = high_resolution_clock::now();
                for (size_t i = 0; i < N; ++i) {
                    bpgm.insert(keys[i]);
                    ins_cnt.fetch_add(1, memory_order_relaxed);
                }
                auto t1 = high_resolution_clock::now();
                double s = duration<double>(t1 - t0).count();
                cout << "  InsertM/s=" << (double)N / 1e6 / s << " (pure insert)\n";
                done.store(true);
                bpgm.flush_all(); // 退出前排空后台（不计入上面 InsertM/s）
                });

            thread querier([&] {
                while (!start.load()) this_thread::yield();
                size_t local_q = 0;
                auto t0 = high_resolution_clock::now();
                while (!done.load() && local_q < Q) {
                    bool want_hit = (local_q & 1) == 0; // 一半命中
                    int x;
                    size_t vis = bpgm.committed(); // 只从“已提交”（pgm_ 可见）的前缀抽命中
                    if (want_hit && vis > 0) {
                        x = keys[local_q % vis];
                    }
                    else {
                        x = keys[local_q % keys.size()] + 123456789; // miss
                    }
                    if (bpgm.contains(x)) hits.fetch_add(1, memory_order_relaxed);
                    qry_cnt.fetch_add(1, memory_order_relaxed);
                    ++local_q;
                }
                auto t1 = high_resolution_clock::now();
                double s = duration<double>(t1 - t0).count();
                cout << "  QueryQPS=" << (double)local_q / s << "\n";
                });

            auto t0 = high_resolution_clock::now();
            start.store(true);
            inserter.join();
            auto t1 = high_resolution_clock::now();
            done.store(true);
            querier.join();

            double insert_s = duration<double>(t1 - t0).count();
            double insert_mps = (double)ins_cnt.load() / 1e6 / insert_s;
            double qps = (double)qry_cnt.load() / insert_s;

            fout << "BufferedPGM," << B << ",Concurrent,"
                << insert_mps << "," << qps << ","
                << ins_cnt.load() << "," << qry_cnt.load() << "," << hits.load() << "\n";
        }
    }

    fout.close();
    cout << "\nResults -> benchmark_concurrent_fair.csv\n";
    return 0;
}
