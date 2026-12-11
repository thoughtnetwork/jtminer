// Copyright (c) 2026 Thought LLC
// Distributed under the GNU General Public License v2 (see LICENSE).
//
// JNI bridge for live.thought.jtminer.algo.NativeMeanSolver

#include <jni.h>
#include "thought_cuckoo.h"
#include <cstdint>
#include <vector>

extern "C" {

JNIEXPORT jlong JNICALL
Java_live_thought_jtminer_algo_NativeMeanSolver_nativeCreate(JNIEnv* env,
                                                             jclass /*cls*/,
                                                             jint graphSize,
                                                             jint nThreads) {
    try {
        thought_cuckoo_ctx* ctx = thought_cuckoo_create(
            static_cast<uint32_t>(graphSize),
            static_cast<uint32_t>(nThreads > 0 ? nThreads : 1));
        if (!ctx && env) {
            jclass oomCls = env->FindClass("java/lang/OutOfMemoryError");
            if (oomCls) {
                env->ThrowNew(oomCls, "Failed to allocate native Cuckoo v2 solver (~1.2 GB free RAM required)");
            }
            return 0;
        }
        return reinterpret_cast<jlong>(ctx);
    } catch (...) {
        if (env) {
            jclass excCls = env->FindClass("java/lang/RuntimeException");
            if (excCls) env->ThrowNew(excCls, "Unexpected native exception in Cuckoo v2 solver init");
        }
        return 0;
    }
}

JNIEXPORT void JNICALL
Java_live_thought_jtminer_algo_NativeMeanSolver_nativeDestroy(JNIEnv* /*env*/,
                                                              jclass /*cls*/,
                                                              jlong handle) {
    try {
        thought_cuckoo_destroy(reinterpret_cast<thought_cuckoo_ctx*>(handle));
    } catch (...) {
    }
}

JNIEXPORT jintArray JNICALL
Java_live_thought_jtminer_algo_NativeMeanSolver_nativeSolve(JNIEnv* env,
                                                            jclass /*cls*/,
                                                            jlong handle,
                                                            jbyteArray sha256Key,
                                                            jint maxSols) {
    if (handle == 0 || !sha256Key || env->GetArrayLength(sha256Key) != 32 || maxSols <= 0) {
        return nullptr;
    }
    try {
        uint8_t keyBuf[32];
        env->GetByteArrayRegion(sha256Key, 0, 32, reinterpret_cast<jbyte*>(keyBuf));

        uint32_t limit = static_cast<uint32_t>(maxSols > 8 ? 8 : maxSols);
        std::vector<uint32_t> sols(static_cast<size_t>(limit) * THOUGHT_CUCKOO_PROOFSIZE);

        int nsols = thought_cuckoo_solve(
            reinterpret_cast<thought_cuckoo_ctx*>(handle),
            keyBuf,
            sols.data(),
            limit);

        if (nsols < 0) {
            // Anomalous nonce skipped safely without crashing JVM; empty array signals error count
            return env->NewIntArray(0);
        }
        if (nsols == 0) {
            return nullptr;
        }

        jsize totalInts = static_cast<jsize>(nsols * THOUGHT_CUCKOO_PROOFSIZE);
        jintArray result = env->NewIntArray(totalInts);
        if (!result) return nullptr;
        env->SetIntArrayRegion(result, 0, totalInts, reinterpret_cast<const jint*>(sols.data()));
        return result;
    } catch (...) {
        return env->NewIntArray(0);
    }
}

JNIEXPORT jint JNICALL
Java_live_thought_jtminer_algo_NativeMeanSolver_nativeVerify(JNIEnv* env,
                                                             jclass /*cls*/,
                                                             jintArray nonces,
                                                             jbyteArray sha256Key,
                                                             jint graphSize,
                                                             jboolean strictEdgeBound) {
    if (!nonces || !sha256Key ||
        env->GetArrayLength(nonces) != THOUGHT_CUCKOO_PROOFSIZE ||
        env->GetArrayLength(sha256Key) != 32) {
        return -1;
    }
    uint32_t nBuf[THOUGHT_CUCKOO_PROOFSIZE];
    uint8_t kBuf[32];
    env->GetIntArrayRegion(nonces, 0, THOUGHT_CUCKOO_PROOFSIZE, reinterpret_cast<jint*>(nBuf));
    env->GetByteArrayRegion(sha256Key, 0, 32, reinterpret_cast<jbyte*>(kBuf));
    return static_cast<jint>(thought_cuckoo_verify(
        nBuf, kBuf, static_cast<uint32_t>(graphSize), strictEdgeBound ? 1 : 0));
}

} // extern "C"
