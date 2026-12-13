// The devices of a stream tab, as the extension's quick pick offers them, and
// when the tab asks for one by itself.

import {view} from 'ivlogcat/web';

import type {DeviceChoice} from '../../src/core/Protocol.js';

const STATUSES: Record<view.DeviceStatus, DeviceChoice['status']> = {
  [view.DeviceStatus.Ready]: 'ready',
  [view.DeviceStatus.Offline]: 'offline',
  [view.DeviceStatus.Unauthorized]: 'unauthorized',
  [view.DeviceStatus.Other]: 'other',
};

/** What a StreamSection of view.fbs gives of its devices. */
export interface DevicesLike {
  devicesLength(): number;
  devices(index: number): {serial(): string|null; status(): view.DeviceStatus}|
      null;
  devicesError(): string|null;
  phase(): view.StreamPhaseKind;
  active(): boolean;
}

export function devicesOf(stream: DevicesLike|undefined): DeviceChoice[] {
  const choices: DeviceChoice[] = [];
  for (let i = 0; i < (stream?.devicesLength() ?? 0); ++i) {
    const device = stream!.devices(i);
    if (device) {
      choices.push({
        serial: device.serial() ?? '',
        status: STATUSES[device.status()] ?? 'other',
      });
    }
  }
  return choices;
}

/**
 * Whether a tab that streams nothing yet may ask for a device: the devices are
 * known, or why they cannot be.
 */
export function mayAsk(stream: DevicesLike|undefined): boolean {
  return stream !== undefined && !stream.active() &&
      stream.phase() === view.StreamPhaseKind.None &&
      (stream.devicesLength() > 0 || stream.devicesError() !== null);
}

/** What the quick pick answers. */
export type DeviceAnswer = {serial: string}|{retry: true}|undefined;

export function asDeviceAnswer(value: unknown): DeviceAnswer {
  if (typeof value !== 'object' || value === null) {
    return undefined;
  }
  if ('retry' in value && value.retry === true) {
    return {retry: true};
  }
  return 'serial' in value && typeof value.serial === 'string' ?
      {serial: value.serial} :
      undefined;
}
