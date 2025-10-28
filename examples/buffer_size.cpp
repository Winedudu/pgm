//#include <iostream>
//#include <vector>
//#include <random>
//#include <chrono>
//#include <fstream>
//#include "pgm/pgm_index_dynamic.hpp"
//#include "pgm/pgm_index_buffered.hpp"  // BufferedPGMIndex
//
//using namespace std;
//using namespace std::chrono;
//
//// 生成随机整数
//vector<int> generate_data(size_t n, int max_val = 1e9) {
//    mt19937 rng(42); // 固定随机种子保证可复现
//    uniform_int_distribution<int> dist(0, max_val);
//    vector<int> data(n);
//    for (size_t i = 0; i < n; i++) data[i] = dist(rng);
//    return data;
//}
//
//int main() {
//    size_t N = 10000000;  // 插入元素个数
//    size_t Q = 100000;    // 查询次数
//    vector<int> keys = generate_data(N);
//
//    vector<int> buffer_sizes = { 16384, 32768, 65536, 131072, 262144, 524288, 1000000, 10000000 };
//
//    ofstream fout("benchmark_results.csv");
//    fout << "Type,BufferSize,InsertTime,QueryTime\n";
//
//    // ========== Baseline: DynamicPGMIndex ==========
//    {
//        pgm::DynamicPGMIndex<int, int> dpgm;
//        auto start = high_resolution_clock::now();
//        for (int k : keys) dpgm.insert_or_assign(k, k);
//        auto end = high_resolution_clock::now();
//        double insert_time = duration<double>(end - start).count();
//
//        // 查询
//        volatile bool dummy; // 防止循环被优化
//        start = high_resolution_clock::now();
//        for (size_t i = 0; i < Q; i++) {
//            //int q = keys[i % N];
//            int q = (i % 2 == 0) ? keys[i % N] : keys[i % N] + 123456789;
//            auto it = dpgm.find(q);
//            dummy = (it != dpgm.end());
//        }
//        end = high_resolution_clock::now();
//        double query_time = duration<double>(end - start).count();
//
//        fout << "DynamicPGM,0," << insert_time << "," << query_time << "\n";
//        cout << "DynamicPGM done." << endl;
//    }
//
//    // ========== BufferedPGMIndex ==========
//    for (int B : buffer_sizes) {
//        cout << "Testing buffer size = " << B << endl;
//
//        pgm::BufferedPGMIndex<int> bpgm(B);
//        auto start = high_resolution_clock::now();
//        for (int k : keys) bpgm.insert(k);
//        // ⚠️ 注意：这里不 flush，保留 buffer 内元素，真实测量动态插入 + buffer 查询
//        auto end = high_resolution_clock::now();
//        double insert_time = duration<double>(end - start).count();
//
//        // 查询
//        volatile size_t hit_count = 0;
//        start = high_resolution_clock::now();
//        for (size_t i = 0; i < Q; i++) {
//            //int q = keys[i % N];
//            int q = (i % 2 == 0) ? keys[i % N] : keys[i % N] + 123456789;
//            if (bpgm.contains(q)) hit_count++;
//        }
//        end = high_resolution_clock::now();
//        double query_time = duration<double>(end - start).count();
//
//        fout << "BufferedPGM," << B << "," << insert_time << "," << query_time << "\n";
//    }
//
//    fout.close();
//    cout << "Results written to benchmark_results.csv" << endl;
//
//    return 0;
//}





//#include <iostream>
//#include <vector>
//#include <random>
//#include <chrono>
//#include <fstream>
//#include <algorithm>
//#include "pgm/pgm_index_dynamic.hpp"
//#include "pgm/pgm_index_buffered.hpp"
//
//using namespace std;
//using namespace std::chrono;
//
//// 生成随机整数
//vector<int> generate_data(size_t n, int max_val = 1e9) {
//    mt19937 rng(42); // 固定随机种子保证可复现
//    uniform_int_distribution<int> dist(0, max_val);
//    vector<int> data(n);
//    for (size_t i = 0; i < n; i++) data[i] = dist(rng);
//    return data;
//}
//
//// 生成查询序列：一半命中，一半未命中
//vector<int> generate_queries(const vector<int>& keys, size_t Q) {
//    mt19937 rng(123); // 固定随机种子
//    vector<int> queries(Q);
//    size_t N = keys.size();
//    for (size_t i = 0; i < Q; i++) {
//        queries[i] = (i % 2 == 0) ? keys[i % N] : keys[i % N] + 123456789;
//    }
//    shuffle(queries.begin(), queries.end(), rng);
//    return queries;
//}
//
//int main() {
//    size_t N = 10000000; // 插入元素个数
//    size_t Q = 1000000;  // 查询次数
//    vector<int> keys = generate_data(N);
//    vector<int> queries = generate_queries(keys, Q);
//
//    vector<int> buffer_sizes = { 16384, 32768, 65536, 131072, 262144, 524288, 1000000, 10000000 };
//
//    ofstream fout("benchmark_results.csv");
//    fout << "Type,BufferSize,Flush,InsertTime,QueryTime,Hits\n";
//
//    // ========== DynamicPGM ==========
//    {
//        pgm::DynamicPGMIndex<int, int> dpgm;
//        auto start = high_resolution_clock::now();
//        for (int k : keys) dpgm.insert_or_assign(k, k);
//        auto end = high_resolution_clock::now();
//        double insert_time = duration<double>(end - start).count();
//
//        volatile size_t hit_count = 0;
//        start = high_resolution_clock::now();
//        for (int q : queries) {
//            auto it = dpgm.find(q);
//            if (it != dpgm.end()) hit_count++;
//        }
//        end = high_resolution_clock::now();
//        double query_time = duration<double>(end - start).count();
//
//        fout << "DynamicPGM,0,Yes," << insert_time << "," << query_time << "," << hit_count << "\n";
//        cout << "DynamicPGM done, Hits=" << hit_count << endl;
//    }
//
//    // ========== BufferedPGMIndex ==========
//    for (int B : buffer_sizes) {
//        cout << "Testing BufferedPGM with buffer=" << B << endl;
//
//        // 测试非 flush 模式（buffer 保留）
//        {
//            pgm::BufferedPGMIndex<int> bpgm(B);
//            auto start = high_resolution_clock::now();
//            for (int k : keys) bpgm.insert(k);
//            auto end = high_resolution_clock::now();
//            double insert_time = duration<double>(end - start).count();
//
//            volatile size_t hit_count = 0;
//            start = high_resolution_clock::now();
//            for (int q : queries) {
//                if (bpgm.contains(q)) hit_count++;
//            }
//            end = high_resolution_clock::now();
//            double query_time = duration<double>(end - start).count();
//
//            fout << "BufferedPGM," << B << ",No," << insert_time << "," << query_time << "," << hit_count << "\n";
//        }
//
//        // 测试 flush 模式（buffer 清空，索引全建好）
//        {
//            pgm::BufferedPGMIndex<int> bpgm(B);
//            auto start = high_resolution_clock::now();
//            for (int k : keys) bpgm.insert(k);
//            bpgm.flush();
//            auto end = high_resolution_clock::now();
//            double insert_time = duration<double>(end - start).count();
//
//            volatile size_t hit_count = 0;
//            start = high_resolution_clock::now();
//            for (int q : queries) {
//                if (bpgm.contains(q)) hit_count++;
//            }
//            end = high_resolution_clock::now();
//            double query_time = duration<double>(end - start).count();
//
//            fout << "BufferedPGM," << B << ",Yes," << insert_time << "," << query_time << "," << hit_count << "\n";
//        }
//    }
//
//    fout.close();
//    cout << "Benchmark finished. Results written to benchmark_results.csv" << endl;
//
//    return 0;
//}




#include <iostream>
#include <vector>
#include <random>
#include <chrono>
#include <fstream>
#include <algorithm>
#include "pgm/pgm_index_dynamic.hpp"
#include "pgm/pgm_index_async_buffered.hpp"

using namespace std;
using namespace std::chrono;

// 生成随机整数
vector<int> generate_data(size_t n, int max_val = 1e9) {
    mt19937 rng(42); // 固定随机种子保证可复现
    uniform_int_distribution<int> dist(0, max_val);
    vector<int> data(n);
    for (size_t i = 0; i < n; i++) data[i] = dist(rng);
    return data;
}

// 生成查询序列：一半命中，一半未命中
vector<int> generate_queries(const vector<int>& keys, size_t Q) {
    mt19937 rng(123); // 固定随机种子
    vector<int> queries(Q);
    size_t N = keys.size();
    for (size_t i = 0; i < Q; i++) {
        queries[i] = (i % 2 == 0) ? keys[i % N] : keys[i % N] + 123456789;
    }
    shuffle(queries.begin(), queries.end(), rng);
    return queries;
}

int main() {
    size_t N = 100000000; // 插入元素个数
    size_t Q = 1'000'000;  // 查询次数
    vector<int> keys = generate_data(N);
    vector<int> queries = generate_queries(keys, Q);

    vector<int> buffer_sizes = { 16384, 32768, 65536, 131072, 262144, 524288, 1'000'000, 10'000'000,100'000'000 };

    ofstream fout("benchmark_results_async.csv");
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

    // ========== BufferedPGMIndex 异步 flush 模式 ==========
    for (int B : buffer_sizes) {
        cout << "Testing BufferedPGMIndex (buffer=" << B << ", async flush)" << endl;

        pgm::BufferedPGMIndex<int> bpgm(B);

        // 插入测试
        auto start = high_resolution_clock::now();
        for (int k : keys) bpgm.insert(k);
        bpgm.flush_all();  // 等待后台线程完成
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

        fout << "BufferedPGM," << B << ",AsyncFlush," << insert_time << "," << query_time << "," << hit_count << "\n";
    }

    fout.close();
    cout << "Benchmark finished. Results written to benchmark_results_async.csv" << endl;
    return 0;
}
