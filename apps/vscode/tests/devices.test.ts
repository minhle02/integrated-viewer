import assert from 'node:assert/strict';
import test from 'node:test';

import {view} from 'ivlogcat/web';

import {asDeviceAnswer, devicesOf, mayAsk} from '../webview/core/Devices.js';

function stream(
    devices: [string, view.DeviceStatus][], error: string|null = null,
    phase = view.StreamPhaseKind.None, active = false) {
  return {
    devicesLength: () => devices.length,
    devices: (index: number) => {
      const device = devices[index];
      return device ? {serial: () => device[0], status: () => device[1]} : null;
    },
    devicesError: () => error,
    phase: () => phase,
    active: () => active,
  };
}

test('devices as the quick pick offers them', () => {
  assert.deepEqual(
      devicesOf(stream([
        ['emulator-5554', view.DeviceStatus.Ready],
        ['R58N91', view.DeviceStatus.Unauthorized],
      ])),
      [
        {serial: 'emulator-5554', status: 'ready'},
        {serial: 'R58N91', status: 'unauthorized'},
      ]);
  assert.deepEqual(devicesOf(undefined), []);
});

test('a tab asks once the devices, or why there are none, are known', () => {
  assert.equal(mayAsk(undefined), false);
  assert.equal(mayAsk(stream([])), false);
  assert.equal(mayAsk(stream([['a', view.DeviceStatus.Ready]])), true);
  assert.equal(mayAsk(stream([], 'adb is not running')), true);
  assert.equal(
      mayAsk(stream([['a', view.DeviceStatus.Ready]], null,
                    view.StreamPhaseKind.Running, true)),
      false);
});

test('the answer of the quick pick is read with care', () => {
  assert.deepEqual(asDeviceAnswer({serial: 'a'}), {serial: 'a'});
  assert.deepEqual(asDeviceAnswer({retry: true}), {retry: true});
  assert.equal(asDeviceAnswer(undefined), undefined);
  assert.equal(asDeviceAnswer({serial: 3}), undefined);
});
