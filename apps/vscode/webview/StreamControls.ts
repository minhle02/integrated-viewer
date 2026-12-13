// The toolbar's controls of a stream tab, as the desktop app's: the device,
// Start or Stop (or Retry when adb cannot be reached), pause, and save.

import {type Intent, view} from 'ivlogcat/web';

import {button, el} from './Dom.js';

/** What the device button says. */
function labelOf(stream: view.StreamSection|undefined, unreachable: boolean):
    string {
  if (unreachable) {
    return 'adb not reachable';
  }
  if (stream?.active()) {
    return stream.serial() ?? '';
  }
  const chosen = stream?.chosen() ?? null;
  if (chosen) {
    return chosen;
  }
  let anyReady = false;
  for (let i = 0; i < (stream?.devicesLength() ?? 0); ++i) {
    anyReady ||= stream!.devices(i)?.status() === view.DeviceStatus.Ready;
  }
  return anyReady ? 'Choose a device' : 'No device';
}

export class StreamControls {
  readonly element: HTMLElement;
  readonly #send: (intent: Intent) => void;
  readonly #device: HTMLButtonElement;
  readonly #deviceLabel: HTMLElement;
  readonly #action: HTMLButtonElement;
  readonly #pause: HTMLButtonElement;
  readonly #save: HTMLButtonElement;
  #act: () => void = () => {};
  #paused = false;

  constructor(send: (intent: Intent) => void, chooseDevice: () => void) {
    this.#send = send;
    this.#deviceLabel = el('span', 'device-label');
    this.#device = button(
        {icon: 'device-mobile', title: 'Choose a device to stream from'},
        chooseDevice);
    this.#device.append(this.#deviceLabel);
    this.#action = button(
        {icon: 'play', text: 'Start', title: 'Start streaming',
         className: 'button primary'},
        () => this.#act());
    this.#pause = button(
        {icon: 'debug-pause', title: 'Pause the view. Capture goes on',
         className: 'icon'},
        () => send(this.#paused ? new view.StreamResumeT() :
                                  new view.StreamPauseT()));
    this.#save = button(
        {icon: 'save', title: 'Save the log of this stream to a file',
         className: 'icon'},
        () => send(new view.StreamSaveT()));
    // Two rows, as the desktop app's: the device over what is done with it.
    this.element = el(
        'div', 'stack', this.#device,
        el('div', 'group', this.#action, this.#pause, this.#save));
  }

  render(stream: view.StreamSection|undefined, following: boolean): void {
    const active = stream?.active() ?? false;
    const unreachable = !active && (stream?.devicesError() ?? null) !== null;
    this.#deviceLabel.textContent = labelOf(stream, unreachable);
    this.#device.disabled = active || unreachable;
    this.#device.classList.toggle('wrong', unreachable);

    const [icon, text, title, act] = active ?
        ['debug-stop', 'Stop', 'Stop streaming',
         () => this.#send(new view.StreamStopT())] :
        unreachable ?
        ['refresh', 'Retry', 'Look for the devices again',
         () => this.#send(new view.DevicesRetryT())] :
        ['play', 'Start', 'Start streaming',
         () => this.#send(new view.StreamStartT())];
    this.#act = act;
    this.#action.replaceChildren(el('i', `codicon codicon-${icon}`), text);
    this.#action.title = title;
    this.#action.disabled =
        !active && !unreachable && !(stream?.canStart() ?? false);

    this.#paused = active && !following;
    this.#pause.disabled = !active;
    this.#pause.classList.toggle('on', this.#paused);
    this.#pause.replaceChildren(el(
        'i', `codicon codicon-${this.#paused ? 'play' : 'debug-pause'}`));
    this.#pause.title = this.#paused ? 'Resume: follow the newest line' :
                                       'Pause the view. Capture goes on';
    this.#save.disabled = !(stream?.canSave() ?? false);
  }
}
