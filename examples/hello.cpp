#include <iostream>
#include <vector>
#include <random>
#include <chrono>
#include <fstream>
#include <algorithm>
#include "pgm/pgm_index_dynamic.hpp"
#include "pgm/pgm_index_async_buffered_pro.hpp"  // ✅ 修改为你刚才的那个hpp

using namespace std;
using namespace std::chrono;

// 生成随机整数
vector<int> generate_data(size_t n, int max_val = 1e9) {
    mt19937 rng(42);
    uniform_int_distribution<int> dist(0, max_val);
    vector<int> data(n);
    for (size_t i = 0; i < n; i++) data[i] = dist(rng);
    return data;
}

// 生成查询序列：一半命中，一半未命中
vector<int> generate_queries(const vector<int>& keys, size_t Q) {
    mt19937 rng(123);
    vector<int> queries(Q);
    size_t N = keys.size();
    for (size_t i = 0; i < Q; i++) {
        queries[i] = (i % 2 == 0) ? keys[i % N] : keys[i % N] + 123456789;
    }
    shuffle(queries.begin(), queries.end(), rng);
    return queries;
}

int main() {
    size_t N = 10'000'000; // 插入元素个数
    size_t Q = 1'000'000;  // 查询次数
    vector<int> keys = generate_data(N);
    vector<int> queries = generate_queries(keys, Q);

    vector<int> buffer_sizes = { 16384, 32768, 65536, 131072, 262144, 524288, 1'000'000, 10'000'000 };

    ofstream fout("benchmark_incremental.csv");
    fout << "Type,BufferSize,Mode,InsertTime,QueryTime,Hits\n";

    // ========== DynamicPGM 基线 ==========
    {
        pgm::DynamicPGMIndex<int, int> dpgm;
        auto start = high_resolution_clock::now();
        for (int k : keys) dpgm.insert_or_assign(k, k);
        auto end = high_resolution_clock::now();
        double insert_time = duration<double>(end - start).count();

        volatile size_t hit_count = 0;
        start = high_resolution_clock::now();
        for (int q : queries) {
            auto it = dpgm.find(q);
            if (it != dpgm.end()) hit_count++;
        }
        end = high_resolution_clock::now();
        double query_time = duration<double>(end - start).count();

        fout << "DynamicPGM,0,Baseline," << insert_time << "," << query_time << "," << hit_count << "\n";
        cout << "DynamicPGM done, Hits=" << hit_count << endl;
    }

    // ========== BufferedPGMIndexIncremental 异步增量 flush ==========
    for (int B : buffer_sizes) {
        cout << "Testing BufferedPGMIndexIncremental (buffer=" << B << ", async incremental flush)" << endl;

        pgm::BufferedPGMIndexIncremental<int> bpgm(B);

        // 插入测试
        auto start = high_resolution_clock::now();
        for (int k : keys) bpgm.insert(k);
        bpgm.flush_all();  // 等待后台合并完成
        auto end = high_resolution_clock::now();
        double insert_time = duration<double>(end - start).count();

        // 查询测试
        volatile size_t hit_count = 0;
        start = high_resolution_clock::now();
        for (int q : queries) {
            if (bpgm.contains(q)) hit_count++;
        }
        end = high_resolution_clock::now();
        double query_time = duration<double>(end - start).count();

        fout << "BufferedPGMIncremental," << B << ",AsyncIncrementalFlush,"
            << insert_time << "," << query_time << "," << hit_count << "\n";
    }

    fout.close();
    cout << "Benchmark finished. Results written to benchmark_incremental.csv" << endl;
    return 0;
}