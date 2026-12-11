// Copyright (c) 2026 Thought LLC
// Distributed under the GNU General Public License v2 (see LICENSE).
//
// Thin wrapper around John Tromp's mean.hpp (EDGEBITS=28 -> graphSize=29)
// accepting raw 32-byte single-SHA256(header80) SipHash keys directly
// (matching Thought Core consensus, bypassing blake2b).

#include "thought_cuckoo.h"

// Pre-include system headers before silencing mean.hpp's diagnostic printf calls
#include <assert.h>
#include <bitset>
#include <chrono>
#include <ctime>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32) || defined(__MINGW32__)
#include <sys/param.h>
#endif
#include <vector>
#include <x86intrin.h>

#ifndef EDGEBITS
#define EDGEBITS 28
#endif
#ifndef BIGEPS
// EDGEBITS=28 has NZ=16384 (half of EDGEBITS=29's 32768), so Tromp's default
// BIGEPS=3/64 is only 6.0 sigma (~1 bucket overflow per ~60k graphs).
// BIGEPS=5/64 raises headroom to 10.0 sigma (<1e-19/graph) for +32 MB RAM.
#define BIGEPS 5/64
#endif
#ifndef TRIMFRAC256
// Similarly, at EDGEBITS=28 (NZ=16384), default TRIMFRAC256=176 gives only
// 6.38 sigma on round-1 surviving edges (~1 overflow per ~200k graphs).
// TRIMFRAC256=208 raises NTRIMMEDZ to 13312 (20.8 sigma) for +12 KB/thread.
#define TRIMFRAC256 208
#endif
#ifndef PROOFSIZE
#define PROOFSIZE 42
#endif
#ifndef SQUASH_OUTPUT
#define SQUASH_OUTPUT 1
#endif

// Silence upstream mean.hpp diagnostic printf calls inside library builds
// and undefine MinGW's <limits.h> MAXPATHLEN macro before mean.hpp's constant
#ifdef MAXPATHLEN
#undef MAXPATHLEN
#endif
#define printf(...) ((void)0)
#include "vendor/cuckoo/cuckoo/mean.hpp"
#undef printf

extern "C" {

void* thought_mean28_create(uint32_t nthreads) {
    if (nthreads == 0) nthreads = 1;
    if (nthreads > NX) nthreads = NX;
    try {
        // 68 trimming rounds is Tromp's default for EDGEBITS < 30; showcycle=true to recover nonces
        return new solver_ctx(nthreads, 68, false, true);
    } catch (...) {
        return nullptr;
    }
}

int thought_mean28_solve(void* handle,
                         const uint8_t sha256_key[32],
                         uint32_t* out_sols,
                         uint32_t max_sols) {
    if (!handle || !sha256_key || (!out_sols && max_sols > 0)) {
        return -1;
    }
    try {
        auto* ctx = static_cast<solver_ctx*>(handle);

        // Seed SipHash keys directly from single-SHA256(header80) (Thought consensus)
        ctx->trimmer->sip_keys.setkeys(reinterpret_cast<const char*>(sha256_key));
        ctx->sols.clear();
        ctx->uxymap.reset();

        int nsols = ctx->solve();
        if (nsols < 0) {
            return -1;
        }
        int written = 0;
        for (int s = 0; s < nsols && static_cast<uint32_t>(written) < max_sols; ++s) {
            const word_t* prf = &ctx->sols[static_cast<size_t>(s) * PROOFSIZE];
            if (verify(const_cast<word_t*>(prf), &ctx->trimmer->sip_keys) == POW_OK) {
                for (int i = 0; i < PROOFSIZE; ++i) {
                    out_sols[static_cast<size_t>(written) * PROOFSIZE + i] = static_cast<uint32_t>(prf[i]);
                }
                ++written;
            }
        }
        return written;
    } catch (...) {
        return -1;
    }
}

void thought_mean28_destroy(void* handle) {
    if (handle) {
        try {
            delete static_cast<solver_ctx*>(handle);
        } catch (...) {
        }
    }
}

} // extern "C"
