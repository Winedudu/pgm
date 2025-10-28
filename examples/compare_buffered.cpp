#include <iostream>
#include <vector>
#include <random>
#include <chrono>
#include "pgm/pgm_index.hpp"
#include "pgm/pgm_index_dynamic.hpp"

using namespace std;
using namespace std::chrono;

template <typename F>
double time_it(F f, int repeats = 1) {
    double total = 0;
    for (int i = 0; i < repeats; i++) {
        auto start = high_resolution_clock::now();
        f();
        auto end = high_resolution_clock::now();
        total += duration<double>(end - start).count();
    }
    return total / repeats;
}

int main() {
    const int N = 100000000;   // number of keys
    const int Q = 10000;    // number of queries
    const int REPEATS = 3;  // repeat for averaging
    const int EPS = 64;     // epsilon for PGM
    const size_t BUFFER_SIZE = 1024;

    cout << "=== Workload: random uniform ===" << endl;
    cout << "N = " << N << ", Queries = " << Q << "\n\n";

    // Generate random data
    vector<int> data(N);
    mt19937 rng(42);
    uniform_int_distribution<int> dist(0, 1e9);
    for (int i = 0; i < N; i++) data[i] = dist(rng);

    // -------- Baseline: DynamicPGMIndex --------
    double t_dyn_insert = time_it([&]() {
        pgm::DynamicPGMIndex<int, int> dindex;
        for (auto x : data) dindex.insert_or_assign(x, x);
        }, REPEATS);

    cout << "[DynamicPGMIndex] Insert " << N
        << " keys avg time (s): " << t_dyn_insert << endl;

    // Build DynamicPGM once for queries
    pgm::DynamicPGMIndex<int, int> dindex;
    for (auto x : data) dindex.insert_or_assign(x, x);

    double t_dyn_query = time_it([&]() {
        for (int i = 0; i < Q; i++) {
            int q = dist(rng);
            dindex.find(q);
        }
        });
    cout << "[DynamicPGMIndex] Query " << Q
        << " times time (s): " << t_dyn_query << endl;

    // -------- BufferedPGM: insert to buffer, flush once --------
    double t_buf_insert = time_it([&]() {
        vector<int> buf;
        buf.reserve(N);
        for (auto x : data) {
            buf.push_back(x);
            if (buf.size() >= BUFFER_SIZE) {
                sort(buf.begin(), buf.end());
                pgm::PGMIndex<int, EPS> idx(buf.begin(), buf.end());
                buf.clear();
            }
        }
        if (!buf.empty()) {
            sort(buf.begin(), buf.end());
            pgm::PGMIndex<int, EPS> idx(buf.begin(), buf.end());
        }
        }, REPEATS);

    cout << "[BufferedPGM buffer=" << BUFFER_SIZE << "] Insert "
        << N << " keys avg time (s): " << t_buf_insert << endl;

    // Build one BufferedPGM for queries
    sort(data.begin(), data.end());
    pgm::PGMIndex<int, EPS> bindex(data.begin(), data.end());

    double t_buf_query = time_it([&]() {
        for (int i = 0; i < Q; i++) {
            int q = dist(rng);
            auto range = bindex.search(q);
            auto lo = data.begin() + range.lo;
            auto hi = data.begin() + range.hi;
            auto it = lower_bound(lo, hi, q);
        }
        });
    cout << "[BufferedPGM] Query " << Q
        << " times time (s): " << t_buf_query << endl;

    // -------- Simple Comparison --------
    cout << "\n=== Summary ===" << endl;
    if (t_dyn_insert < t_buf_insert)
        cout << "DynamicPGMIndex is faster for insertions." << endl;
    else
        cout << "BufferedPGM is faster for insertions." << endl;

    if (t_dyn_query < t_buf_query)
        cout << "DynamicPGMIndex is faster for queries." << endl;
    else
        cout << "BufferedPGM is faster for queries." << endl;

    return 0;
}
