// Copyright (c) 2026 Thought LLC
// Distributed under the GNU General Public License v2 (see LICENSE).
//
// Unified C ABI dispatcher for Thought Cuckoo v2:
//   - graphSize == 29 (EDGEBITS=28): delegates to John Tromp's mean.hpp (mean28_solver.cpp)
//   - graphSize <= 24 (e.g. regtest graphSize == 20): exact strict-v2 union-find cycle finder

#include "thought_cuckoo.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <utility>
#include <vector>

extern "C" {
void* thought_mean28_create(uint32_t nthreads);
int thought_mean28_solve(void* handle, const uint8_t sha256_key[32], uint32_t* out_sols, uint32_t max_sols);
void thought_mean28_destroy(void* handle);
}

namespace {

static inline uint64_t read_le64(const uint8_t* p) {
    return (uint64_t)p[0] | ((uint64_t)p[1] << 8) | ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24) |
           ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) | ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
}

static inline uint64_t rotl64(uint64_t x, uint64_t b) {
    return (x << b) | (x >> (64 - b));
}

struct local_siphash_keys {
    uint64_t k0, k1, k2, k3;
    void setkeys(const uint8_t keybuf[32]) {
        k0 = read_le64(keybuf);
        k1 = read_le64(keybuf + 8);
        k2 = read_le64(keybuf + 16);
        k3 = read_le64(keybuf + 24);
    }
    uint64_t siphash24(uint64_t nonce) const {
        uint64_t v0 = k0, v1 = k1, v2 = k2, v3 = k3 ^ nonce;
        auto sipround = [&]() {
            v0 += v1; v2 += v3; v1 = rotl64(v1, 13);
            v3 = rotl64(v3, 16); v1 ^= v0; v3 ^= v2;
            v0 = rotl64(v0, 32); v2 += v1; v0 += v3;
            v1 = rotl64(v1, 17); v3 = rotl64(v3, 21);
            v1 ^= v2; v3 ^= v0; v2 = rotl64(v2, 32);
        };
        sipround(); sipround();
        v0 ^= nonce;
        v2 ^= 0xffULL;
        sipround(); sipround(); sipround(); sipround();
        return (v0 ^ v1) ^ (v2 ^ v3);
    }
};

static inline uint32_t sipnode_raw(const local_siphash_keys& keys, uint32_t nonce, uint32_t uorv, uint32_t edgemask) {
    return static_cast<uint32_t>(keys.siphash24(2ULL * nonce + uorv) & edgemask);
}

struct SmallExactSolver {
    static constexpr unsigned int MAXPATHLEN = 8192;
    uint32_t graph_size;
    uint32_t nedges;
    uint32_t nnodes;
    uint32_t edgemask;
    std::vector<uint32_t> cuckoo;
    uint32_t us[MAXPATHLEN];
    uint32_t vs[MAXPATHLEN];

    explicit SmallExactSolver(uint32_t gs)
        : graph_size(gs),
          nedges(1U << (gs - 1)),
          nnodes(1U << gs),
          edgemask((1U << (gs - 1)) - 1),
          cuckoo(1U + (1U << gs), 0) {}

    int path(uint32_t u, uint32_t* out) {
        int nu = 0;
        for (; u; u = cuckoo[u]) {
            if (++nu >= static_cast<int>(MAXPATHLEN)) {
                return -1;
            }
            out[nu] = u;
        }
        return nu;
    }

    int solve(const uint8_t sha256_key[32], uint32_t* out_sols, uint32_t max_sols) {
        local_siphash_keys keys;
        keys.setkeys(sha256_key);
        std::fill(cuckoo.begin(), cuckoo.end(), 0U);

        int written = 0;
        for (uint32_t nonce = 0; nonce < nedges && static_cast<uint32_t>(written) < max_sols; ++nonce) {
            uint32_t u0 = 2U * sipnode_raw(keys, nonce, 0, edgemask);
            if (u0 == 0) continue; // 0 is nil sentinel
            uint32_t v0 = 2U * sipnode_raw(keys, nonce, 1, edgemask) + 1U;
            uint32_t u = cuckoo[u0];
            uint32_t v = cuckoo[v0];
            us[0] = u0;
            vs[0] = v0;

            int nu = path(u, us);
            int nv = path(v, vs);
            if (nu < 0 || nv < 0) continue;

            if (us[nu] == vs[nv]) {
                int minv = (nu < nv) ? nu : nv;
                for (nu -= minv, nv -= minv; us[nu] != vs[nv]; ++nu, ++nv) {}
                int len = nu + nv + 1;
                if (len == THOUGHT_CUCKOO_PROOFSIZE) {
                    std::set<std::pair<uint32_t, uint32_t>> cycle;
                    cycle.insert(std::make_pair(us[0], vs[0]));
                    int cnu = nu, cnv = nv;
                    while (cnu--) cycle.insert(std::make_pair(us[(cnu + 1) & ~1], us[cnu | 1]));
                    while (cnv--) cycle.insert(std::make_pair(vs[cnv | 1], vs[(cnv + 1) & ~1]));

                    uint32_t sol[THOUGHT_CUCKOO_PROOFSIZE];
                    int found = 0;
                    for (uint32_t e = 0; e < nedges && found < THOUGHT_CUCKOO_PROOFSIZE; ++e) {
                        std::pair<uint32_t, uint32_t> ep(
                            2U * sipnode_raw(keys, e, 0, edgemask),
                            2U * sipnode_raw(keys, e, 1, edgemask) + 1U
                        );
                        auto it = cycle.find(ep);
                        if (it != cycle.end()) {
                            sol[found++] = e;
                            cycle.erase(it);
                        }
                    }
                    if (found == THOUGHT_CUCKOO_PROOFSIZE &&
                        thought_cuckoo_verify(sol, sha256_key, graph_size, 1) == 0) {
                        std::memcpy(&out_sols[static_cast<size_t>(written) * THOUGHT_CUCKOO_PROOFSIZE],
                                    sol, sizeof(sol));
                        ++written;
                    }
                }
                continue;
            }
            if (nu < nv) {
                while (nu--) cuckoo[us[nu + 1]] = us[nu];
                cuckoo[u0] = v0;
            } else {
                while (nv--) cuckoo[vs[nv + 1]] = vs[nv];
                cuckoo[v0] = u0;
            }
        }
        return written;
    }
};

} // namespace

struct thought_cuckoo_ctx {
    uint32_t graph_size;
    void* mean28;
    SmallExactSolver* small;
};

extern "C" {

thought_cuckoo_ctx* thought_cuckoo_create(uint32_t graph_size, uint32_t nthreads) {
    try {
        if (graph_size == 29) {
            void* m = thought_mean28_create(nthreads);
            if (!m) return nullptr;
            try {
                return new thought_cuckoo_ctx{graph_size, m, nullptr};
            } catch (...) {
                thought_mean28_destroy(m);
                return nullptr;
            }
        }
        if (graph_size >= 12 && graph_size <= 24) {
            auto* s = new SmallExactSolver(graph_size);
            try {
                return new thought_cuckoo_ctx{graph_size, nullptr, s};
            } catch (...) {
                delete s;
                return nullptr;
            }
        }
    } catch (...) {
        return nullptr;
    }
    return nullptr;
}

int thought_cuckoo_solve(thought_cuckoo_ctx* ctx,
                         const uint8_t sha256_key[32],
                         uint32_t* out_sols,
                         uint32_t max_sols) {
    if (!ctx || !sha256_key) return -1;
    try {
        if (ctx->mean28) {
            return thought_mean28_solve(ctx->mean28, sha256_key, out_sols, max_sols);
        }
        if (ctx->small) {
            return ctx->small->solve(sha256_key, out_sols, max_sols);
        }
    } catch (...) {
        return -1;
    }
    return -1;
}

void thought_cuckoo_destroy(thought_cuckoo_ctx* ctx) {
    if (!ctx) return;
    try {
        if (ctx->mean28) thought_mean28_destroy(ctx->mean28);
        if (ctx->small) delete ctx->small;
        delete ctx;
    } catch (...) {
    }
}

int thought_cuckoo_verify(const uint32_t nonces[THOUGHT_CUCKOO_PROOFSIZE],
                          const uint8_t sha256_key[32],
                          uint32_t graph_size,
                          int strict_edge_bound) {
    if (!nonces || !sha256_key || graph_size < 12 || graph_size > 31) return -1;
    uint32_t nnodes = 1U << graph_size;
    uint32_t nedges = 1U << (graph_size - 1);
    uint32_t edgemask = nedges - 1;
    uint32_t maxnonce = strict_edge_bound ? edgemask : nnodes;

    local_siphash_keys keys;
    keys.setkeys(sha256_key);

    uint32_t uvs[2 * THOUGHT_CUCKOO_PROOFSIZE];
    uint32_t xor0 = 0, xor1 = 0;
    for (uint32_t n = 0; n < THOUGHT_CUCKOO_PROOFSIZE; ++n) {
        if (nonces[n] > maxnonce) return 1; // POW_TOO_BIG
        if (n && nonces[n] <= nonces[n - 1]) return 2; // POW_TOO_SMALL
        xor0 ^= uvs[2 * n]     = (sipnode_raw(keys, nonces[n], 0, edgemask) << 1) | 0U;
        xor1 ^= uvs[2 * n + 1] = (sipnode_raw(keys, nonces[n], 1, edgemask) << 1) | 1U;
    }
    if (xor0 | xor1) return 3; // POW_NON_MATCHING

    uint32_t n = 0, i = 0, j;
    do {
        for (uint32_t k = j = i; (k = (k + 2) % (2 * THOUGHT_CUCKOO_PROOFSIZE)) != i;) {
            if (uvs[k] == uvs[i]) {
                if (j != i) return 4; // POW_BRANCH
                j = k;
            }
        }
        if (j == i) return 5; // POW_DEAD_END
        i = j ^ 1;
        ++n;
    } while (i != 0);
    return (n == THOUGHT_CUCKOO_PROOFSIZE) ? 0 : 6; // POW_OK : POW_SHORT_CYCLE
}

} // extern "C"
