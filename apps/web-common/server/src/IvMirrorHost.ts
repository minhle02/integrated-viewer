/**
 * A mirror that a backend runs one time and shares with many viewers. The host
 * site sets `window.ivMirrorHost` before the viewer starts, as it does for
 * `window.ivAdbHost`. Without it, each viewer starts a scrcpy of its own on the
 * device. See docs/features/shared-mirror/DESIGN.md.
 */

/** One display of a device. */
export interface IvDisplay {
  /** The logical id of Android. */
  id: number;
  /** In pixels, or 0 if it is not known. */
  width: number;
  height: number;
  /** What shows the display, such as "Built-in Screen". */
  device?: string;
}

/** What to mirror. */
export interface IvMirrorRequest {
  serial: string;
  displayId: number;
}

/** An input of the user. Points are in pixels of a video of the given size. */
export type IvInput =
  | {
      type: 'touch';
      action: 'down' | 'up' | 'move';
      /**
       * Tells the fingers of one viewer apart: -2 is the mouse, 100 to 102 a
       * swipe of three fingers, and 1000 or more the plugins. Each viewer uses
       * the same numbers.
       */
      pointerId: number;
      x: number;
      y: number;
      videoWidth: number;
      videoHeight: number;
    }
  | {
      type: 'scroll';
      x: number;
      y: number;
      videoWidth: number;
      videoHeight: number;
      /** From -16 to 16. */
      dx: number;
      dy: number;
      buttons: number;
    }
  | {
      type: 'key';
      action: 'down' | 'up';
      /** Android's key code and meta state. */
      keycode: number;
      repeat: number;
      meta: number;
    }
  | {type: 'text'; text: string}
  /** Back, or turns the screen on if it is off. */
  | {type: 'backOrScreenOn'; action: 'down' | 'up'};

/** What the host tells the viewer of one mirror. */
export interface IvMirrorEvents {
  /** The mirror runs. It must come in 15 s, or the viewer closes the mirror. */
  started(info: {deviceName: string; width: number; height: number}): void;
  /** The video has a new size, such as after a rotation. */
  sized(size: {width: number; height: number}): void;
  /** The video, as a media track of WebRTC. The viewer never stops the track. */
  track(track: MediaStreamTrack): void;
  /**
   * The video as H.264 in Annex B, for a site that has no WebRTC. Strongly
   * discouraged. A key frame has its SPS and PPS in front. `pts` is in
   * microseconds. Give `track` or `packet` for one mirror, not both.
   */
  packet(packet: {bytes: Uint8Array; isKeyFrame: boolean; pts: number}): void;
  /** The state of the link. The viewer does not show it yet. */
  link(state: {transport: string; roundTripMs?: number}): void;
  /** The mirror is over, with the reason for people. The last event. */
  stopped(reason: string): void;
}

/** The place of this viewer in one shared mirror. */
export interface IvMirror {
  /** Must not wait. */
  send(input: IvInput): void;
  /** Leaves the mirror. The events after it mean nothing. */
  close(): void;
}

export interface IvMirrorHost {
  /** The choice on the Settings page. "Shared mirror" if there is none. */
  title?: string;
  /**
   * True: the viewer uses this mirror until the user picks another source.
   * Without it, the default is the scrcpy of each viewer.
   */
  isDefault?: boolean;
  /**
   * The displays of a device. Rejects with the reason, for people. The viewer
   * gives up after 10 s, and aborts the signal.
   */
  displays(
    serial: string,
    options: {signal: AbortSignal},
  ): Promise<IvDisplay[]>;
  /** Joins the mirror of a display. Returns at once: the news goes to events. */
  open(request: IvMirrorRequest, events: IvMirrorEvents): IvMirror;
}

declare global {
  interface Window {
    ivMirrorHost?: IvMirrorHost;
  }
}
