/**
 * Against a real backend. Skipped unless `IV_BACKEND_URL` is set, to the backend
 * itself or to a server that forwards `/api` to it:
 *
 *     IV_BACKEND_URL=http://127.0.0.1:7878 npm test
 *
 * The other specs run against test doubles, which does not show that the client
 * and the backend agree. This one does. It needs an ADB server on the backend
 * machine, and the logcat case a device on it. Node has no WebRTC, so it goes
 * over the WebSocket, by way of the fallback.
 */
import {afterAll, describe, expect, it} from 'vitest';
import type {IvAdbStream} from './IvAdbHost';
import {sessionConfig} from './host';
import {AdbHost} from './tunnel/AdbHost';
import {SessionManager} from './tunnel/SessionManager';

const BACKEND_URL = process.env.IV_BACKEND_URL;

const signal = (): AbortSignal => AbortSignal.timeout(10_000);

/** Reads exactly `count` bytes, and keeps what came with them for later. */
class Reader {
  private rest = new Uint8Array(0);

  constructor(private readonly stream: IvAdbStream) {}

  async take(count: number): Promise<string> {
    while (this.rest.length < count) {
      const chunk = await this.stream.read({signal: signal()});
      if (chunk === null) {
        throw new Error('the connection ended early');
      }
      const joined = new Uint8Array(this.rest.length + chunk.length);
      joined.set(this.rest);
      joined.set(chunk, this.rest.length);
      this.rest = joined;
    }
    const taken = this.rest.slice(0, count);
    this.rest = this.rest.slice(count);
    return new TextDecoder().decode(taken);
  }

  /** The text that follows its own length, written as 4 hex digits. */
  async counted(): Promise<string> {
    return this.take(Number.parseInt(await this.take(4), 16));
  }
}

async function ask(stream: IvAdbStream, service: string): Promise<void> {
  const length = service.length.toString(16).padStart(4, '0');
  await stream.write(new TextEncoder().encode(length + service));
}

describe.skipIf(!BACKEND_URL)('AdbHost against a real backend', () => {
  const manager = new SessionManager(
    sessionConfig(BACKEND_URL ?? 'http://unused/'),
  );
  const host = new AdbHost(manager);

  afterAll(() => manager.dispose());

  it('answers host:version', async () => {
    const stream = await host.open({signal: signal()});
    const reader = new Reader(stream);
    await ask(stream, 'host:version');
    expect(await reader.take(4)).toBe('OKAY');
    expect(await reader.counted()).toMatch(/^[0-9a-f]{4}$/);
    stream.close();
  });

  it('refuses a port the backend does not allow', async () => {
    await expect(
      new AdbHost(manager, 9).open({signal: signal()}),
    ).rejects.toThrow('the host does not allow ADB connections');
  });

  it('carries a device list that stays open, and a log', async (context) => {
    const watch = await host.open({signal: signal()});
    const list = new Reader(watch);
    await ask(watch, 'host:track-devices');
    expect(await list.take(4)).toBe('OKAY');
    const ready = (await list.counted())
      .split('\n')
      .map((line) => line.split('\t'))
      .find(([, state]) => state === 'device');
    if (ready === undefined) {
      watch.close();
      context.skip();
      return;
    }

    // A second connection while the first stays open.
    const log = await host.open({signal: signal()});
    const reader = new Reader(log);
    await ask(log, `host:transport:${ready[0]}`);
    expect(await reader.take(4)).toBe('OKAY');
    await ask(log, 'exec:logcat -v threadtime -T 1');
    expect(await reader.take(4)).toBe('OKAY');
    // Only that something comes: it is the device's own log.
    expect((await reader.take(16)).length).toBe(16);
    log.close();
    watch.close();
  }, 30_000);
});
