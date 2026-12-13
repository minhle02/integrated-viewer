// The code under core/ runs without VSCode and without a page, so that these
// tests can run it.

import assert from 'node:assert/strict';
import {readdirSync, readFileSync} from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import {ROOT} from './support.js';

function sources(folder: string): string[] {
  const at = path.join(ROOT, folder);
  return readdirSync(at)
      .filter((name) => name.endsWith('.ts'))
      .map((name) => path.join(at, name));
}

test('core imports no vscode, and touches no page', () => {
  const files = [...sources('src/core'), ...sources('webview/core')];
  assert.ok(files.length > 5);
  for (const file of files) {
    const text = readFileSync(file, 'utf8');
    assert.doesNotMatch(text, /from 'vscode'/, file);
    assert.doesNotMatch(text, /\b(document|window)\./, file);
  }
});

test('src/core imports no value of the SDK, as both sides take it', () => {
  for (const file of sources('src/core')) {
    const text = readFileSync(file, 'utf8');
    assert.doesNotMatch(text, /^import \{[^}]*\} from 'ivlogcat/m, file);
  }
});
