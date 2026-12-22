import {describe, expect, it, vi} from 'vitest';
import type {Stream} from 'packetmux';
import {createAdbHost, sessionConfig, type Manager} from './host';

describe('sessionConfig', () => {
  it('uses the origin of the page, wherever the page is under it', () => {
    const config = sessionConfig('https://example.test:8443/viewer/logcat.html');
    expect(config.wsUrlFor('id')).toBe(
      'wss://example.test:8443/api/v3/transport/ws',
    );
    expect(config.rtcOfferUrlFor?.('id')).toBe(
      'https://example.test:8443/api/v3/transport/rtc/offer',
    );
  });

  it('does not ask for TLS on a page served without it', () => {
    const config = sessionConfig('http://localhost:8080/');
    expect(config.wsUrlFor('id')).toBe(
      'ws://localhost:8080/api/v3/transport/ws',
    );
  });

  it('adds a token to both addresses', () => {
    const config = sessionConfig('http://localhost/', 'a b&c');
    expect(config.wsUrlFor('id')).toContain('?token=a%20b%26c');
    expect(config.rtcOfferUrlFor?.('id')).toContain('?token=a%20b%26c');
  });

  it('prefers WebRTC, unless the page asks for the WebSocket', () => {
    expect(sessionConfig('http://localhost/').mode).toBe('webrtc');
    expect(sessionConfig('http://localhost/?tunnel=websocket').mode).toBe(
      'websocket',
    );
  });
});

describe('createAdbHost', () => {
  function harness(): {
    page: EventTarget;
    made: Array<{openStream: ReturnType<typeof vi.fn>; disposed: boolean}>;
    open: () => Promise<unknown>;
  } {
    const page = new EventTarget();
    const made: Array<{
      openStream: ReturnType<typeof vi.fn>;
      disposed: boolean;
    }> = [];
    const host = createAdbHost(page, () => {
      const stream = {
        waitAccepted: async () => undefined,
        reset: () => undefined,
      } as unknown as Stream;
      const manager = {openStream: vi.fn(async () => stream), disposed: false};
      made.push(manager);
      return {
        openStream: manager.openStream,
        dispose: async () => {
          manager.disposed = true;
        },
      } as unknown as Manager;
    });
    return {
      page,
      made,
      open: () => host.open({signal: new AbortController().signal}),
    };
  }

  it('connects only when a connection is first wanted, and once', async () => {
    const {made, open} = harness();
    expect(made).toHaveLength(0);
    await open();
    await open();
    expect(made).toHaveLength(1);
    expect(made[0].openStream).toHaveBeenCalledTimes(2);
  });

  it('ends the session when the page is left, and starts another after', async () => {
    const {page, made, open} = harness();
    await open();

    page.dispatchEvent(new Event('pagehide'));
    expect(made[0].disposed).toBe(true);

    await open();
    expect(made).toHaveLength(2);
    expect(made[1].disposed).toBe(false);
  });
});
