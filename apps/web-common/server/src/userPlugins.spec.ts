/**
 * The arguments that a site gives to the plugins, as `UserPlugins.js` of the
 * pages writes them. It runs here with a file system that the test plays.
 */
import {readFileSync} from 'node:fs';
import {describe, expect, it, vi} from 'vitest';

const SCRIPT = readFileSync(
  new URL('../../UserPlugins.js', import.meta.url),
  'utf8',
);

/** Loads the page with these arguments, and gives the files and the warnings. */
async function load(ivPluginArgs: unknown) {
  const files: Record<string, string> = {};
  const folders = new Set<string>();
  const FS = {
    mkdir: (path: string) => folders.add(path),
    analyzePath: (path: string) => ({exists: folders.has(path)}),
    writeFile: (path: string, bytes: Uint8Array) => {
      expect(folders).toContain(path.slice(0, path.lastIndexOf('/')));
      files[path] = new TextDecoder().decode(bytes);
    },
  };
  const Module: {preRun?: Array<() => void>} = {};
  const window: Record<string, unknown> = {ivPluginArgs};
  const warn = vi.fn();
  new Function('window', 'Module', 'FS', 'console', SCRIPT)(
    window, Module, FS, {warn, error: vi.fn()});
  await (window.ivLoadUserPlugins as () => Promise<void>)();
  Module.preRun?.forEach((run) => run());
  return {files, warnings: warn.mock.calls.map((call) => call.join(' '))};
}

describe('window.ivPluginArgs', () => {
  it('goes to a file for each argument, by the name of the plugin', async () => {
    const {files, warnings} = await load({
      'remote-logs': {ticket: 'T 1/ä', empty: ''},
      other: {ticket: 'T-2'},
    });
    expect(files).toEqual({
      '/plugin-args/remote-logs/ticket': 'T 1/ä',
      '/plugin-args/remote-logs/empty': '',
      '/plugin-args/other/ticket': 'T-2',
    });
    expect(warnings).toEqual([]);
  });

  it('does nothing when the site gives none', async () => {
    expect(await load(undefined)).toEqual({files: {}, warnings: []});
  });

  it('skips what breaks a rule, and never logs a value', async () => {
    const {files, warnings} = await load({
      good: {
        ticket: 'T-1',
        number: 5,
        long: 'secret'.repeat(1000),
        '../up': 'secret',
        gone: null,
      },
      '../bad': {ticket: 'secret'},
      Upper: {ticket: 'secret'},
      text: 'secret',
    });
    expect(files).toEqual({'/plugin-args/good/ticket': 'T-1'});
    expect(warnings).toHaveLength(7);
    expect(warnings.join()).not.toContain('secret');
  });

  it('takes at most 32 arguments for a plugin', async () => {
    const many = Object.fromEntries(
      Array.from({length: 40}, (_, index) => [`a${index}`, 'x']));
    const {files, warnings} = await load({good: many});
    expect(Object.keys(files)).toHaveLength(32);
    expect(warnings).toHaveLength(8);
  });

  it('warns of a value that is not an object', async () => {
    const {files, warnings} = await load('T-1');
    expect(files).toEqual({});
    expect(warnings).toHaveLength(1);
  });
});
