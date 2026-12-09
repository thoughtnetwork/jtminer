/*
 * jtminer Java mining software for the Thought Network
 *
 * Copyright (c) 2026 Thought LLC
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 2, as
 * published by the Free Software Foundation.
 */
package live.thought.jtminer.data;

import java.util.Arrays;
import java.util.Locale;

/**
 * Minimal BIP-350 Bech32m decoder for Thought Core v0.18.5 P2PQH addresses
 * (tht1..., ttht1..., dtht1..., rtht1...).
 */
public final class Bech32m
{
  private static final String CHARSET = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
  private static final int[]  CHARSET_REV = new int[128];
  private static final int    BECH32M_CONST = 0x2bc830a3;
  private static final int[]  GEN = { 0x3b6a57b2, 0x26508e6d, 0x1ea119fa, 0x3d4233dd, 0x2a1462b3 };

  static
  {
    Arrays.fill(CHARSET_REV, -1);
    for (int i = 0; i < CHARSET.length(); i++)
    {
      CHARSET_REV[CHARSET.charAt(i)] = i;
    }
  }

  private Bech32m()
  {
  }

  private static int polymod(int[] values)
  {
    int chk = 1;
    for (int v : values)
    {
      int b = chk >>> 25;
      chk = ((chk & 0x1ffffff) << 5) ^ v;
      for (int i = 0; i < 5; i++)
      {
        if (((b >>> i) & 1) != 0)
        {
          chk ^= GEN[i];
        }
      }
    }
    return chk;
  }

  private static int[] hrpExpand(String hrp)
  {
    int n = hrp.length();
    int[] ret = new int[n * 2 + 1];
    for (int i = 0; i < n; i++)
    {
      ret[i] = hrp.charAt(i) >>> 5;
      ret[i + n + 1] = hrp.charAt(i) & 31;
    }
    ret[n] = 0;
    return ret;
  }

  /**
   * Decodes a Thought P2PQH Bech32m address into its canonical 36-byte scriptPubKey:
   *   0x01 &lt;scheme_id&gt; 0x20 &lt;pk_hash[32]&gt; 0xb9 (OP_CHECKPQSIG)
   *
   * Returns null if addr is not a Thought P2PQH Bech32m address.
   * Throws IllegalArgumentException if addr has a P2PQH prefix but invalid Bech32m encoding.
   */
  public static byte[] decodeP2PQHScript(String addr)
  {
    if (addr == null)
    {
      return null;
    }
    String lower = addr.toLowerCase(Locale.ROOT);
    if (!(lower.startsWith("tht1") || lower.startsWith("ttht1") || lower.startsWith("dtht1") || lower.startsWith("rtht1")))
    {
      return null;
    }
    boolean hasLower = false;
    boolean hasUpper = false;
    for (int i = 0; i < addr.length(); i++)
    {
      char c = addr.charAt(i);
      if (c < 33 || c > 126)
      {
        throw new IllegalArgumentException("Invalid character in Bech32m address");
      }
      if (c >= 'a' && c <= 'z') hasLower = true;
      if (c >= 'A' && c <= 'Z') hasUpper = true;
    }
    if (hasLower && hasUpper)
    {
      throw new IllegalArgumentException("Mixed case in Bech32m address");
    }

    int sep = lower.lastIndexOf('1');
    if (sep < 1 || sep + 7 > lower.length())
    {
      throw new IllegalArgumentException("Invalid Bech32m separator position");
    }
    String hrp = lower.substring(0, sep);
    int dataLen = lower.length() - sep - 1;
    int[] data = new int[dataLen];
    for (int i = 0; i < dataLen; i++)
    {
      char c = lower.charAt(sep + 1 + i);
      int d = (c < 128) ? CHARSET_REV[c] : -1;
      if (d == -1)
      {
        throw new IllegalArgumentException("Invalid Bech32m data character: " + c);
      }
      data[i] = d;
    }

    int[] exp = hrpExpand(hrp);
    int[] combined = new int[exp.length + data.length];
    System.arraycopy(exp, 0, combined, 0, exp.length);
    System.arraycopy(data, 0, combined, exp.length, data.length);
    if (polymod(combined) != BECH32M_CONST)
    {
      throw new IllegalArgumentException("Invalid Bech32m checksum for address: " + addr);
    }

    int payloadLen = data.length - 6;
    if (payloadLen < 2)
    {
      throw new IllegalArgumentException("P2PQH payload too short");
    }
    int scheme = data[0];
    if (scheme != 0x01 && scheme != 0x02)
    {
      throw new IllegalArgumentException("Unsupported P2PQH scheme: " + scheme);
    }

    // Convert 5-bit payload[1..payloadLen-1] to 8-bit pk_hash (32 bytes, strict zero padding)
    byte[] pkHash = new byte[32];
    int outIdx = 0;
    int acc = 0;
    int bits = 0;
    for (int i = 1; i < payloadLen; i++)
    {
      acc = (acc << 5) | data[i];
      bits += 5;
      while (bits >= 8)
      {
        bits -= 8;
        if (outIdx >= 32)
        {
          throw new IllegalArgumentException("P2PQH pk_hash exceeds 32 bytes");
        }
        pkHash[outIdx++] = (byte) ((acc >>> bits) & 0xff);
      }
    }
    if (outIdx != 32 || bits >= 5 || ((acc << (8 - bits)) & 0xff) != 0)
    {
      throw new IllegalArgumentException("Invalid P2PQH pk_hash padding/length");
    }

    byte[] script = new byte[36];
    script[0] = 0x01;
    script[1] = (byte) scheme;
    script[2] = 0x20;
    System.arraycopy(pkHash, 0, script, 3, 32);
    script[35] = (byte) 0xb9; // OP_CHECKPQSIG
    return script;
  }
}
