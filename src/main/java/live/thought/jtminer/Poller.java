/*
 * jtminer Java mining software for the Thought Network
 * 
 * Copyright (c) 2018 - 2019, Thought Network LLC
 * 
 * Based on code from Litecoin JMiner
 * Copyright 2011  LitecoinPool.org
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 2, as 
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
 *
 */
package live.thought.jtminer;

import java.io.IOException;
import java.lang.reflect.Field;
import java.security.AccessControlException;
import java.util.List;
import java.util.Map;
import java.util.Observable;
import java.util.concurrent.atomic.AtomicBoolean;

import live.thought.jtminer.data.BlockImpl;
import live.thought.jtminer.util.Console;
import live.thought.thought4j.ThoughtClientInterface;
import live.thought.thought4j.ThoughtClientInterface.BlockTemplate;

public class Poller extends Observable implements Runnable
{
  protected long                   retryPause       = 10000;
  protected ThoughtClientInterface client;

  protected AtomicBoolean          moreElectricity  = new AtomicBoolean(false);
  protected Work                   currentWork      = null;
  protected long                   currentHeight    = 0;
  protected String                 currentBits      = null;
  protected int[]                  workMutex        = new int[0];

  protected List<Integer>          voteBits;
  protected int                    overrideGraphSize = 0;

  public Poller(ThoughtClientInterface client)
  {
    this.client = client;
  }
  
  public Poller(ThoughtClientInterface client, List<Integer> voteBits)
  {
    this.client = client;
    this.voteBits = voteBits;
  }

  public Poller(ThoughtClientInterface client, List<Integer> voteBits, int overrideGraphSize)
  {
    this.client = client;
    this.voteBits = voteBits;
    this.overrideGraphSize = overrideGraphSize;
  }

  private static int readTemplateInt(BlockTemplate bl, String key, int defaultVal)
  {
    try
    {
      // thought4j BlockTemplate implementation extends MapWrapper with field "m"
      Class<?> cls = bl.getClass();
      while (cls != null)
      {
        try
        {
          Field f = cls.getDeclaredField("m");
          f.setAccessible(true);
          Object mapObj = f.get(bl);
          if (mapObj instanceof Map)
          {
            Object val = ((Map<?, ?>) mapObj).get(key);
            if (val instanceof Number)
            {
              return ((Number) val).intValue();
            }
          }
          break;
        }
        catch (NoSuchFieldException nsfe)
        {
          cls = cls.getSuperclass();
        }
      }
    }
    catch (Exception ignored)
    {
    }
    return defaultVal;
  }

  public synchronized void shutdown()
  {
    moreElectricity.set(false);
    this.notifyAll();
  }

  public synchronized Work getWork()
  {
    Work retval = null;

    retval = currentWork;

    return retval;
  }

  public long getRetryPause()
  {
    return retryPause;
  }

  @Override
  public void run()
  {
    Console.debug("Starting poller.", 2);
    moreElectricity.set(true);
    boolean notified = false;
    // Make initial connection for poller
    BlockTemplate bl = null;
    String longpollid = null;

    while (moreElectricity.get())
    {
      try
      {
        bl = client.getBlockTemplate(longpollid);
        longpollid = bl.longpollid();
        if (null != bl.longpollid())
        {
          if (!notified)
          {
            setChanged();
            notifyObservers(Notification.LONG_POLLING_ENABLED);
            notified = true;
          }
          String newBits = bl.bits();
          boolean heightChanged = (bl.height() != currentHeight);
          boolean bitsChanged = (newBits != null && !newBits.equals(currentBits));
          if (heightChanged || bitsChanged)
          {
            if (heightChanged)
            {
              setChanged();
              notifyObservers(Notification.NEW_BLOCK_DETECTED);
            }
            int cuckooVer = readTemplateInt(bl, "cuckoo_version", 1);
            int graphSize = readTemplateInt(bl, "graphsize", cuckooVer >= 2 ? 29 : 24);
            if (overrideGraphSize > 0)
            {
              graphSize = overrideGraphSize;
              cuckooVer = 2;
            }
            Console.output(String.format("@|cyan Block %d (cuckoo v%d, graphsize=%d, bits=%s)|@",
                bl.height(), cuckooVer, graphSize, newBits));

            Work w = new Work(bl, cuckooVer, graphSize);
            if (null != voteBits)
            {
              BlockImpl b = w.getBlock();
              for (int i : voteBits)
              {
                b.addVoteBit(i);
              }
            }
            synchronized (workMutex)
            {
              currentWork = w;
              currentHeight = bl.height();
              currentBits = newBits;
            }
            setChanged();
            notifyObservers(Notification.NEW_WORK);
          }
        }
        else
        {
          setChanged();
          notifyObservers(Notification.LONG_POLLING_FAILED);
        }
      }
      catch (Exception e)
      {
        setChanged();
        if (e instanceof IllegalArgumentException)
        {
          notifyObservers(Notification.AUTHENTICATION_ERROR);
          shutdown();
          break;
        }
        else if (e instanceof AccessControlException)
        {
          notifyObservers(Notification.PERMISSION_ERROR);
          shutdown();
          break;
        }
        else if (e instanceof IOException)
        {
          notifyObservers(Notification.CONNECTION_ERROR);
        }
        else
        {
          //e.printStackTrace();
          notifyObservers(Notification.COMMUNICATION_ERROR);
        }
        try
        {
          currentWork = null;
          Thread.sleep(retryPause);
        }
        catch (InterruptedException ie)
        {
        }
      }
    }
  }

}
