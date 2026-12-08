/*
 * jtminer Java mining software for the Thought Network
 *
 * Copyright (c) 2026 Thought LLC
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 2, as
 * published by the Free Software Foundation.
 */
package live.thought.jtminer.algo;

import java.io.Closeable;

/**
 * JNI wrapper around the native Thought Cuckoo v2 solver (John Tromp's mean.hpp
 * for graphSize=29 / EDGEBITS=28, and exact strict-v2 solver for regtest graphSize=20).
 *
 * Expects the 32-byte single-SHA256 digest of the 80-byte Thought block header
 * (matching Thought Core consensus, bypassing blake2b).
 */
public class NativeMeanSolver implements Closeable
{
  private static final boolean LOADED;
  private static final Throwable LOAD_ERROR;

  static
  {
    boolean ok = false;
    Throwable err = null;
    try
    {
      String explicitPath = System.getProperty("thought.cuckoo.lib");
      if (explicitPath != null && !explicitPath.isEmpty())
      {
        System.load(explicitPath);
      }
      else
      {
        System.loadLibrary("thought_cuckoo_jni");
      }
      ok = true;
    }
    catch (Throwable t)
    {
      err = t;
    }
    LOADED = ok;
    LOAD_ERROR = err;
  }

  private long      handle;
  private final int graphSize;
  private final int nThreads;

  public static boolean isAvailable()
  {
    return LOADED;
  }

  public static Throwable getLoadError()
  {
    return LOAD_ERROR;
  }

  public NativeMeanSolver(int graphSize, int nThreads)
  {
    if (!LOADED)
    {
      throw new IllegalStateException("Native Cuckoo v2 library not loaded", LOAD_ERROR);
    }
    this.graphSize = graphSize;
    this.nThreads = Math.max(1, nThreads);
    this.handle = nativeCreate(this.graphSize, this.nThreads);
    if (this.handle == 0L)
    {
      throw new IllegalStateException("Failed to initialize native Cuckoo v2 solver for graphSize=" + graphSize);
    }
  }

  public int getGraphSize()
  {
    return graphSize;
  }

  public int getThreads()
  {
    return nThreads;
  }

  /**
   * Solve one graph keyed by 32-byte single-SHA256(header80).
   * Returns packed solutions (length = nSols * 42) or null if none found.
   */
  public int[] solvePacked(byte[] sha256Key, int maxSols)
  {
    if (handle == 0L)
    {
      throw new IllegalStateException("NativeMeanSolver is closed");
    }
    return nativeSolve(handle, sha256Key, maxSols);
  }

  public static boolean verify(int[] nonces, byte[] sha256Key, int graphSize, boolean strictEdgeBound)
  {
    if (!LOADED)
    {
      return false;
    }
    return nativeVerify(nonces, sha256Key, graphSize, strictEdgeBound) == 0;
  }

  @Override
  public synchronized void close()
  {
    if (handle != 0L)
    {
      nativeDestroy(handle);
      handle = 0L;
    }
  }

  private static native long nativeCreate(int graphSize, int nThreads);

  private static native void nativeDestroy(long handle);

  private static native int[] nativeSolve(long handle, byte[] sha256Key, int maxSols);

  private static native int nativeVerify(int[] nonces, byte[] sha256Key, int graphSize, boolean strictEdgeBound);
}
