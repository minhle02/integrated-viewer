/**
 * Puts a real PacketMux `Server` behind a fake socket or data channel, so a spec runs the real
 * transport and the real protocol with only the network missing.
 *
 * Test double only — app code must never import this.
 */
import type {Server} from 'packetmux';
import {memoryTransportPair} from 'packetmux/testing';

/** What `FakeWebSocket` and `FakeDataChannel` both offer. */
export interface Wire {
  onSend: ((message: Uint8Array) => void) | null;
  onClosed: (() => void) | null;
  deliver(message: Uint8Array): void;
  setBufferedAmount(value: number): void;
  closeFromPeer(): void;
}

export function connectToServer(server: Server, wire: Wire): void {
  const [near, far] = memoryTransportPair();
  void server.serve(far);
  wire.onSend = (message): void => {
    wire.setBufferedAmount(0); // nothing here limits how fast the wire drains
    void near.send(message);
  };
  wire.onClosed = (): void => void near.breakConnection();
  void (async (): Promise<void> => {
    try {
      for (;;) {
        wire.deliver(await near.recv());
      }
    } catch {
      wire.closeFromPeer();
    }
  })();
}
