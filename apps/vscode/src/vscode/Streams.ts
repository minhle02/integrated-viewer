// The parts of streaming that VSCode draws: the quick pick of a device, and
// the status bar's word on what records.

import * as vscode from 'vscode';

import type {DeviceChoice} from '../core/Protocol.js';

import type {TabRegistry} from './TabRegistry.js';

/** Why a device cannot be streamed from, as the desktop app says it. */
const NOTES: Record<DeviceChoice['status'], string> = {
  ready: 'ready',
  offline: 'offline',
  unauthorized: 'allow this computer on the device',
  other: 'not ready',
};

interface DeviceItem extends vscode.QuickPickItem {
  device?: DeviceChoice;
  retry?: true;
}

/** The device to stream from, a wish to look again, or nothing. */
export async function chooseDevice(devices: DeviceChoice[]):
    Promise<{serial: string}|{retry: true}|undefined> {
  const items: DeviceItem[] = devices.map((device) => ({
    label: `$(device-mobile) ${device.serial}`,
    description: NOTES[device.status],
    device,
  }));
  items.push({label: '$(refresh) Look again', retry: true});
  const picked = await vscode.window.showQuickPick(items, {
    title: 'Stream from a device',
    placeHolder: devices.length === 0 ? 'No devices connected' :
                                        'Choose a device to stream from',
  });
  if (picked?.retry) {
    return {retry: true};
  }
  const device = picked?.device;
  if (!device) {
    return undefined;
  }
  if (device.status !== 'ready') {
    void vscode.window.showWarningMessage(
        `Cannot stream from ${device.serial}: ${NOTES[device.status]}.`);
    return undefined;
  }
  return {serial: device.serial};
}

/** "Recording" in the status bar, while any tab of this window records. */
export class RecordingItem implements vscode.Disposable {
  readonly #item: vscode.StatusBarItem;
  readonly #subscription: vscode.Disposable;

  constructor(registry: TabRegistry) {
    this.#item = vscode.window.createStatusBarItem(
        'ivlogcat.recording', vscode.StatusBarAlignment.Left, 0);
    this.#item.name = 'Log Viewer recording';
    this.#subscription = registry.onDidChange(() => this.#update(registry));
  }

  dispose(): void {
    this.#subscription.dispose();
    this.#item.dispose();
  }

  #update(registry: TabRegistry): void {
    const recording =
        registry.tabs().filter((tab) => tab.latest?.stream?.running);
    const first = recording[0];
    if (!first) {
      this.#item.hide();
      return;
    }
    const serials = recording.map((tab) => tab.latest!.stream!.serial);
    this.#item.text = recording.length === 1 ?
        `$(record) Recording ${serials[0]}` :
        `$(record) Recording ${recording.length} devices`;
    this.#item.tooltip = `Streaming from ${serials.join(', ')}. Click to show.`;
    this.#item.command = {
      command: 'ivlogcat.revealTab',
      title: 'Show',
      arguments: [{kind: 'tab', id: first.id}],
    };
    this.#item.show();
  }
}
