/**
 * The mirrors that the backend runs one time and shares, on the WebRTC
 * connection of the page's session. The video comes on media tracks. The rest
 * is JSON on a small data channel of its own, so that a touch does not wait
 * behind the ADB data in PacketMux.
 *
 * The messages are those of `webserver/shared_mirror/schema.py` of the backend.
 */
import type {
  IvDisplay,
  IvInput,
  IvMirror,
  IvMirrorEvents,
  IvMirrorHost,
  IvMirrorRequest,
} from '../IvMirrorHost';
import type {
  RtcDataChannelLike,
  RtcPeerConnectionLike,
  RtcReceiverLike,
} from './WebRtcTransport';

/** Must match `CHANNEL_LABEL` and `CHANNEL_ID` on the backend. */
export const MIRROR_CHANNEL_LABEL = 'mirror';
export const MIRROR_CHANNEL_ID = 1;
/** The viewer shows two mirrors at most. */
export const MIRROR_TRACKS = 2;
/** Above this much queued input, a move is left out: the next one replaces it. */
export const MOVES_HIGH_WATER_BYTES = 16 * 1024;

const NO_WEBRTC =
  'the shared mirror needs WebRTC, and the host is not connected with it. ' +
  'Reload the page to try again.';
const LOST = 'the connection to the host was lost';

type Message = {id: number} & (
  | {type: 'displays'; displays: IvDisplay[]}
  | {type: 'failed'; reason: string}
  | {type: 'started'; deviceName: string; width: number; height: number}
  | {type: 'sized'; width: number; height: number}
  | {type: 'stopped'; reason: string}
);

/** Gets the messages that have its id, until it is removed. */
interface Listener {
  message(message: Message): void;
  lost(): void;
}

/** The mirror's part of one WebRTC connection. */
class MirrorLink {
  public readonly opened: Promise<void>;
  private readonly channel: RtcDataChannelLike;
  private readonly receivers: RtcReceiverLike[] = [];
  private readonly inUse = new Set<number>();
  private readonly listeners = new Map<number, Listener>();
  private nextId = 1;
  private settle: {open: () => void; fail: (error: Error) => void};

  constructor(pc: RtcPeerConnectionLike) {
    for (let index = 0; index < MIRROR_TRACKS; ++index) {
      const {receiver} = pc.addTransceiver('video', {direction: 'recvonly'});
      // As little delay as the browser can do. Without it, some add a buffer.
      if ('jitterBufferTarget' in receiver) {
        receiver.jitterBufferTarget = 0;
      }
      this.receivers.push(receiver);
    }
    this.channel = pc.createDataChannel(MIRROR_CHANNEL_LABEL, {
      ordered: true,
      negotiated: true,
      id: MIRROR_CHANNEL_ID,
    });
    let open = (): void => undefined;
    let fail = (_error: Error): void => undefined;
    this.opened = new Promise((resolve, reject) => {
      open = resolve;
      fail = reject;
    });
    this.settle = {open, fail};
    this.opened.catch(() => undefined); // Perhaps nobody waits for it.
    this.channel.onopen = (): void => this.settle.open();
    this.channel.onmessage = ({data}): void => this.receive(data);
  }

  public get queued(): number {
    return this.channel.bufferedAmount;
  }

  /** Listens under a new id. */
  public listen(listener: Listener): number {
    this.listeners.set(this.nextId, listener);
    return this.nextId++;
  }

  public forget(id: number): void {
    this.listeners.delete(id);
  }

  public send(message: object): void {
    if (this.channel.readyState === 'open') {
      this.channel.send(JSON.stringify(message));
    }
  }

  /** The number of a free track, or null. */
  public takeTrack(): number | null {
    for (let index = 0; index < this.receivers.length; ++index) {
      if (!this.inUse.has(index)) {
        this.inUse.add(index);
        return index;
      }
    }
    return null;
  }

  public giveBackTrack(index: number): void {
    this.inUse.delete(index);
  }

  public track(index: number): MediaStreamTrack {
    return this.receivers[index].track;
  }

  /** The connection is over. */
  public lost(): void {
    this.settle.fail(new Error(LOST));
    const listeners = [...this.listeners.values()];
    this.listeners.clear();
    for (const listener of listeners) {
      listener.lost();
    }
  }

  private receive(data: unknown): void {
    if (typeof data !== 'string') {
      return;
    }
    const message = JSON.parse(data) as Message;
    this.listeners.get(message.id)?.message(message);
  }
}

/** One open mirror. */
class SharedMirror implements IvMirror {
  private link: MirrorLink | null = null;
  private id = 0;
  private trackIndex = 0;
  private over = false;

  constructor(private readonly events: IvMirrorEvents) {}

  public join(link: MirrorLink, request: IvMirrorRequest): void {
    if (this.over) {
      return;
    }
    const index = link.takeTrack();
    if (index === null) {
      this.stop('the host shows no more mirrors at the same time');
      return;
    }
    this.link = link;
    this.trackIndex = index;
    this.id = link.listen({
      message: (message) => this.receive(message),
      lost: () => this.stop(LOST),
    });
    link.send({type: 'open', id: this.id, track: index, ...request});
  }

  public stop(reason: string): void {
    if (this.leave()) {
      this.events.stopped(reason);
    }
  }

  public send(input: IvInput): void {
    const isMove = input.type === 'touch' && input.action === 'move';
    if (!this.link || (isMove && this.link.queued > MOVES_HIGH_WATER_BYTES)) {
      return;
    }
    this.link.send({type: 'input', id: this.id, input});
  }

  public close(): void {
    const {link, id} = this;
    if (this.leave()) {
      link?.send({type: 'close', id});
    }
  }

  /** False if it was over already. */
  private leave(): boolean {
    if (this.over) {
      return false;
    }
    this.over = true;
    this.link?.forget(this.id);
    this.link?.giveBackTrack(this.trackIndex);
    this.link = null;
    return true;
  }

  private receive(message: Message): void {
    switch (message.type) {
      case 'started': {
        const {deviceName, width, height} = message;
        const track = this.link!.track(this.trackIndex);
        this.events.started({deviceName, width, height});
        this.events.track(track);
        break;
      }
      case 'sized':
        this.events.sized({width: message.width, height: message.height});
        break;
      case 'stopped':
        this.stop(message.reason);
        break;
    }
  }
}

export class MirrorHost implements IvMirrorHost {
  public readonly title = 'Shared mirror';
  private link: MirrorLink | null = null;

  /** `connect` resolves when the session has a connection of any kind. */
  constructor(private readonly connect: () => Promise<unknown>) {}

  /** The `RtcPeerExtension` of the session. */
  public readonly attach = (pc: RtcPeerConnectionLike): (() => void) => {
    const link = new MirrorLink(pc);
    this.link = link;
    return () => {
      if (this.link === link) {
        this.link = null;
      }
      link.lost();
    };
  };

  public async displays(
    serial: string,
    {signal}: {signal: AbortSignal},
  ): Promise<IvDisplay[]> {
    const link = await this.ready();
    signal.throwIfAborted();
    return new Promise((resolve, reject) => {
      const done = (): void => {
        link.forget(id);
        signal.removeEventListener('abort', onAbort);
      };
      const onAbort = (): void => {
        done();
        reject(signal.reason);
      };
      const id = link.listen({
        message: (message) => {
          done();
          if (message.type === 'displays') {
            resolve(message.displays);
          } else if (message.type === 'failed') {
            reject(new Error(message.reason));
          }
        },
        lost: () => {
          done();
          reject(new Error(LOST));
        },
      });
      signal.addEventListener('abort', onAbort);
      link.send({type: 'displays', id, serial});
    });
  }

  public open(request: IvMirrorRequest, events: IvMirrorEvents): IvMirror {
    const mirror = new SharedMirror(events);
    this.ready().then(
      (link) => mirror.join(link, request),
      (error: unknown) =>
        mirror.stop(error instanceof Error ? error.message : String(error)),
    );
    return mirror;
  }

  private async ready(): Promise<MirrorLink> {
    await this.connect();
    if (this.link === null) {
      throw new Error(NO_WEBRTC);
    }
    const link = this.link;
    await link.opened;
    return link;
  }
}
