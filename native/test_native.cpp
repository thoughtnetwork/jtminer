// Copyright (c) 2026 Thought LLC
// Distributed under the GNU General Public License v2 (see LICENSE).
//
// Standalone native C++ verification harness for libthought_cuckoo.so:
// Verifies strict-v2 42-cycle solutions for both regtest (gs=20) and
// production (gs=29 / EDGEBITS=28) using single-SHA256 SipHash keys.

#include "thought_cuckoo.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static void fill_deterministic_key(uint8_t key[32], uint32_t nonce) {
    // Deterministic 32-byte test key (simulates single-SHA256(header80))
    for (int i = 0; i < 32; ++i) {
        key[i] = static_cast<uint8_t>((nonce * 131U + i * 37U + 0x5AU) & 0xFFU);
    }
    key[0] ^= static_cast<uint8_t>(nonce & 0xFFU);
    key[1] ^= static_cast<uint8_t>((nonce >> 8) & 0xFFU);
}

static bool test_graph(uint32_t gs, uint32_t nthreads, uint32_t max_nonces) {
    thought_cuckoo_ctx* ctx = thought_cuckoo_create(gs, nthreads);
    if (!ctx) {
        fprintf(stderr, "ERROR: thought_cuckoo_create(gs=%u) returned NULL\n", gs);
        return false;
    }
    uint32_t sols[4 * THOUGHT_CUCKOO_PROOFSIZE];
    uint32_t edgemask = (1U << (gs - 1)) - 1;
    bool found = false;

    for (uint32_t nonce = 0; nonce < max_nonces && !found; ++nonce) {
        uint8_t key[32];
        fill_deterministic_key(key, nonce);
        int nsols = thought_cuckoo_solve(ctx, key, sols, 4);
        if (nsols < 0) {
            fprintf(stderr, "ERROR: thought_cuckoo_solve returned %d\n", nsols);
            thought_cuckoo_destroy(ctx);
            return false;
        }
        for (int s = 0; s < nsols; ++s) {
            const uint32_t* prf = &sols[s * THOUGHT_CUCKOO_PROOFSIZE];
            int rc = thought_cuckoo_verify(prf, key, gs, 1);
            if (rc != 0) {
                fprintf(stderr, "ERROR: verify failed rc=%d for gs=%u nonce=%u\n", rc, gs, nonce);
                thought_cuckoo_destroy(ctx);
                return false;
            }
            for (int i = 0; i < THOUGHT_CUCKOO_PROOFSIZE; ++i) {
                if (prf[i] > edgemask) {
                    fprintf(stderr, "ERROR: nonce[%d]=%u > edgemask=%u\n", i, prf[i], edgemask);
                    thought_cuckoo_destroy(ctx);
                    return false;
                }
            }
            printf("PASS gs=%u nonce=%u first=%u last=%u\n", gs, nonce, prf[0], prf[THOUGHT_CUCKOO_PROOFSIZE - 1]);
            found = true;
            break;
        }
    }
    thought_cuckoo_destroy(ctx);
    if (!found) {
        fprintf(stderr, "ERROR: no solution found for gs=%u within %u nonces\n", gs, max_nonces);
    }
    return found;
}

int main() {
    if (!test_graph(20, 4, 200)) return 1;
    if (!test_graph(29, 8, 200)) return 1;
    return 0;
}
