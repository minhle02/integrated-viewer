import assert from 'node:assert/strict';
import test from 'node:test';

import * as flatbuffers from 'flatbuffers';
import {view} from 'ivlogcat/web';

import {refOf, UserColors} from '../webview/core/UserColors.js';

const HUES = ['Red', 'Orange', 'Yellow', 'Green', 'Cyan', 'Blue', 'Purple',
              'Magenta'];
const SHADES = ['lightest', 'lighter', '', 'darker', 'darkest'];

/** The section as the app sends it, with made-up colors: rgb is the index. */
function section(): view.UserColorsSection {
  const swatches: view.UserSwatchT[] = [];
  for (let index = 0; index < 40; ++index) {
    swatches.push(new view.UserSwatchT(index, index < 20 ? 0 : 0xffffff));
  }
  const builder = new flatbuffers.Builder(256);
  builder.finish(new view.StateT(
      view.Section.UserColorsSection,
      new view.UserColorsSectionT(HUES, SHADES, 2, swatches)).pack(builder));
  const state = view.State.getRootAsState(
      new flatbuffers.ByteBuffer(builder.asUint8Array()));
  return state.section(new view.UserColorsSection()) as view.UserColorsSection;
}

test('the colors are read from the section the app sends', () => {
  const colors = UserColors.from(section());
  assert.equal(colors.hues.length, 8);
  assert.equal(colors.trueShade, 2);
  // Blue lighter: shade 1, hue 5.
  assert.equal(colors.rgb({hue: 5, shade: 1}), '#00000d');
  assert.equal(colors.ink({hue: 5, shade: 1}), '#000000');
  assert.equal(colors.ink({hue: 0, shade: 4}), '#ffffff');
  assert.equal(colors.label({hue: 5, shade: 1}), 'Blue lighter');
  assert.equal(colors.label({hue: 5, shade: 2}), 'Blue');
});

test('a look is the text color, or the color behind the ink', () => {
  const colors = UserColors.from(section());
  assert.deepEqual(colors.look({hue: 1, shade: 2}, view.UserColorStyle.Text),
                   {rgb: '#000011', ink: '#000000', highlight: false});
  assert.deepEqual(
      colors.look({hue: 1, shade: 3}, view.UserColorStyle.Highlight),
      {rgb: '#000019', ink: '#ffffff', highlight: true});
  assert.equal(colors.look(null, view.UserColorStyle.Text), null);
  // A color the app does not have draws as none.
  assert.equal(colors.look({hue: 8, shade: 0}, view.UserColorStyle.Text), null);
  assert.equal(colors.look({hue: 0, shade: 5}, view.UserColorStyle.Text), null);
});

test('a row or a filter with no color has no reference', () => {
  assert.equal(refOf(null), null);
});
