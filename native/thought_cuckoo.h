// Copyright (c) 2026 Thought LLC
// Distributed under the GNU General Public License v2 (see LICENSE).

#ifndef THOUGHT_CUCKOO_H
#define THOUGHT_CUCKOO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define THOUGHT_CUCKOO_PROOFSIZE 42

typedef struct thought_cuckoo_ctx thought_cuckoo_ctx;

/**
 * Create a reusable Cuckoo v2 solver context.
 * @param graph_size  Node bit count (29 for mainnet/testnet/devnet, 20 for regtest).
 * @param nthreads    Number of worker threads (>= 1).
 * @return            Opaque solver context, or NULL on unsupported graph_size/OOM.
 */
thought_cuckoo_ctx* thought_cuckoo_create(uint32_t graph_size, uint32_t nthreads);

/**
 * Solve a single Cuckoo v2 graph instance keyed by the 32-byte single-SHA256
 * digest of the 80-byte serialized Thought block header (NOT blake2b).
 *
 * @param ctx         Solver context from thought_cuckoo_create().
 * @param sha256_key  32-byte single-SHA256 hash of the 80-byte block header.
 * @param out_sols    Output buffer of at least (max_sols * 42) uint32_t entries.
 * @param max_sols    Maximum number of 42-cycle solutions to write.
 * @return            Number of valid strict-v2 42-cycle solutions written (>= 0),
 *                    or negative on error.
 */
int thought_cuckoo_solve(thought_cuckoo_ctx* ctx,
                         const uint8_t sha256_key[32],
                         uint32_t* out_sols,
                         uint32_t max_sols);

/**
 * Destroy a solver context and release bucket memory.
 */
void thought_cuckoo_destroy(thought_cuckoo_ctx* ctx);

/**
 * Verify a 42-cycle proof against a 32-byte SHA256(header80) SipHash key.
 * @param strict_edge_bound  1 for Cuckoo v2 (nonce <= edgemask), 0 for legacy v1.
 * @return                   0 on POW_OK, non-zero error code otherwise.
 */
int thought_cuckoo_verify(const uint32_t nonces[THOUGHT_CUCKOO_PROOFSIZE],
                          const uint8_t sha256_key[32],
                          uint32_t graph_size,
                          int strict_edge_bound);

#ifdef __cplusplus
}
#endif

#endif // THOUGHT_CUCKOO_H
