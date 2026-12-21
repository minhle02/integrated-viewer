/**
 * This site's side of the viewer, built into `host.js`, which `index.html` loads
 * before the viewer starts. It sets `window.ivAdbHost`, and `window.ivRemote`
 * when the page's address names a ticket, as `?ticket=android-logs`: the logs
 * are then the host's, and its engine reads them.
 *
 * The backend is reached on the page's own origin, under `/api`, so there is no
 * CORS and no mixed content: whatever serves the page forwards it. WebRTC is
 * tried first, and `?tunnel=websocket` in the page's address skips it.
 */
import type {IvAdbHost} from './IvAdbHost';
import {createRemote, remoteUrl, ticketOf} from './remote';
import {AdbHost} from './tunnel/AdbHost';
import {SessionManager, type SessionManagerConfig} from './tunnel/SessionManager';
import {RTC_OFFER_PATH} from './tunnel/WebRtcTransport';

export const TRANSPORT_WS_PATH = '/api/v3/transport/ws';

/** How to reach the backend of the page at `pageUrl`. */
export function sessionConfig(
  pageUrl: string,
  token: string | null = null,
): SessionManagerConfig {
  const page = new URL(pageUrl);
  const socket = page.protocol === 'https:' ? 'wss:' : 'ws:';
  // The local backend needs no token. A site that does passes one here.
  const query = token === null ? '' : `?token=${encodeURIComponent(token)}`;
  return {
    wsUrlFor: () => `${socket}//${page.host}${TRANSPORT_WS_PATH}${query}`,
    rtcOfferUrlFor: () => `${page.origin}${RTC_OFFER_PATH}${query}`,
    mode: page.searchParams.get('tunnel') === 'websocket' ? 'websocket' : 'webrtc',
  };
}

export type Manager = Pick<SessionManager, 'openStream' | 'dispose'>;

/**
 * One session for the whole page, made when it is first needed. Leaving the page
 * ends it, which frees the backend's WebRTC slot at once. A page that comes back
 * from the browser's cache starts another.
 */
export function createAdbHost(
  page: EventTarget,
  createManager: () => Manager,
): IvAdbHost {
  let manager: Manager | null = null;
  page.addEventListener('pagehide', () => {
    void manager?.dispose();
    manager = null;
  });
  return new AdbHost({
    openStream: (...args) => (manager ??= createManager()).openStream(...args),
  });
}

// There is no window in the tests.
if (typeof window !== 'undefined') {
  const ticket = ticketOf(window.location.href);
  if (ticket !== null) {
    window.ivRemote ??= createRemote(
      ticket,
      new WebSocket(remoteUrl(window.location.href)),
    );
  }
  window.ivAdbHost ??= createAdbHost(
    window,
    () => new SessionManager(sessionConfig(window.location.href)),
  );
}
