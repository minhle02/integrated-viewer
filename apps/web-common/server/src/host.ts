/**
 * This site's side of the viewer, built into `host.js`, which each page loads
 * before the viewer starts. It sets `window.ivAdbHost` and
 * `window.ivMirrorHost`, which share one connection to the backend.
 *
 * The backend is reached on the page's own origin, under `/api`, so there is no
 * CORS and no mixed content: whatever serves the page forwards it. WebRTC is
 * tried first, and `?tunnel=websocket` in the page's address skips it.
 */
import type {IvAdbHost} from './IvAdbHost';
import type {IvMirrorHost} from './IvMirrorHost';
import {AdbHost} from './tunnel/AdbHost';
import {MirrorHost} from './tunnel/MirrorHost';
import {SessionManager, type SessionManagerConfig} from './tunnel/SessionManager';
import {
  RTC_OFFER_PATH,
  type RtcPeerExtension,
} from './tunnel/WebRtcTransport';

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

export type Manager = Pick<
  SessionManager,
  'openStream' | 'ensureConnected' | 'dispose'
>;

/**
 * One session for the whole page, made when it is first needed. Leaving the page
 * ends it, which frees the backend's WebRTC slot at once. A page that comes back
 * from the browser's cache starts another.
 */
export function createHosts(
  page: EventTarget,
  createManager: (rtcExtension: RtcPeerExtension) => Manager,
): {adb: IvAdbHost; mirror: IvMirrorHost} {
  let manager: Manager | null = null;
  page.addEventListener('pagehide', () => {
    void manager?.dispose();
    manager = null;
  });
  const session = (): Manager => (manager ??= createManager(mirror.attach));
  const mirror = new MirrorHost(() => session().ensureConnected());
  const adb = new AdbHost({
    openStream: (...args) => session().openStream(...args),
  });
  return {adb, mirror};
}

// There is no window in the tests.
if (typeof window !== 'undefined') {
  const {adb, mirror} = createHosts(
    window,
    (rtcExtension) =>
      new SessionManager({
        ...sessionConfig(window.location.href),
        rtcExtension,
      }),
  );
  window.ivAdbHost ??= adb;
  // With `isDefault: true` on it, the viewer uses it until the user picks
  // another mirror source.
  window.ivMirrorHost ??= mirror;
}
