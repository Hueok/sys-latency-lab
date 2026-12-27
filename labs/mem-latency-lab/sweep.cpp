#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <vector>

struct alignas(64) Node {
    Node* next;
    uint8_t pad[64 - sizeof(Node*)];
};

// The chain travel each node exactly once
static void build_chain(Node* nodes, size_t n, bool random_order) {
    if (random_order && n > 1) {
        // Sattolo algorithm
        std::vector<size_t> idx(n);
        std::iota(idx.begin(), idx.end(), 0);
        std::mt19937_64 rng(42);
        for (size_t i = n - 1; i > 0; --i) {
            std::uniform_int_distribution<size_t> dist(0, i - 1);
            std::swap(idx[i], idx[dist(rng)]);
        }
        for (size_t i = 0; i < n; ++i) {
            nodes[i].next = &nodes[idx[i]];
        }
    } else { // prefetcher can expect next inst
        for (size_t i = 0; i < n; ++i) {
            nodes[i].next = &nodes[(i + 1) % n];
        }
    }
}

static double measure_ns(size_t kb, bool random_order) {
    const size_t bytes = kb * 1024;
    const size_t n = bytes / sizeof(Node);

    void* raw = nullptr;
    if (posix_memalign(&raw, 4096, n * sizeof(Node)) != 0) {
        std::cerr << "posix_memalign failed\n";
        std::abort();
    }
    auto* nodes = static_cast<Node*>(raw);
    build_chain(nodes, n, random_order);

    // warming-up : traversal each node
    Node* p = &nodes[0];
    for (size_t i = 0; i < n; ++i) p = p->next;

    const size_t steps = std::max<size_t>(n * 4, 16'000'000);
    auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < steps; ++i) {
        p = p->next;
    }
    // prevent compile optimization(removing non-using pointer p) : consume p
    Node* volatile sink = p;
    auto t1 = std::chrono::steady_clock::now();
    (void)sink;

    std::free(raw);
    const double total_ns =
        std::chrono::duration<double, std::nano>(t1 - t0).count();
    return total_ns / static_cast<double>(steps);
}

int main() {
    std::cout << "size_kb,seq_ns,rand_ns\n";
    for (size_t kb = 4; kb <= 262144; kb *= 2) {
        double seq_ns = measure_ns(kb, false);
        double rand_ns = measure_ns(kb, true);
        std::cout << kb << "," << std::fixed << std::setprecision(2)
                  << seq_ns << "," << rand_ns << "\n";
    }
    return 0;
}
