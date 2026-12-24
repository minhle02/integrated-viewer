// The 40 user colors of filters, as the app sends them in UserColorsSection:
// the same in every theme, and not those of the VSCode theme. The page keeps
// no copy of its own.

import {view} from 'ivlogcat/web';

/** One user color: a hue and a shade, as view.fbs numbers them. */
export interface ColorRef {
  hue: number;
  shade: number;
}

/** How a line in a look is drawn. */
export interface Look {
  rgb: string;        // "#4d4dff"
  ink: string;        // black or white: text on rgb
  highlight: boolean; // rgb behind the text, else rgb is the text's
}

function hex(value: number): string {
  return `#${value.toString(16).padStart(6, '0')}`;
}

/** The color of a filter or a row, if it has one. */
export function refOf(color: view.UserColor|null): ColorRef|null {
  return color === null ? null : {hue: color.hue(), shade: color.shade()};
}

export class UserColors {
  readonly hues: string[];
  readonly shades: string[];
  readonly trueShade: number;
  readonly #rgb: string[];
  readonly #ink: string[];

  private constructor(
      hues: string[], shades: string[], trueShade: number, rgb: string[],
      ink: string[]) {
    this.hues = hues;
    this.shades = shades;
    this.trueShade = trueShade;
    this.#rgb = rgb;
    this.#ink = ink;
  }

  static from(section: view.UserColorsSection): UserColors {
    const hues: string[] = [];
    for (let i = 0; i < section.huesLength(); ++i) {
      hues.push(section.hues(i) ?? '');
    }
    const shades: string[] = [];
    for (let i = 0; i < section.shadesLength(); ++i) {
      shades.push(section.shades(i) ?? '');
    }
    const rgb: string[] = [];
    const ink: string[] = [];
    for (let i = 0; i < section.swatchesLength(); ++i) {
      const swatch = section.swatches(i)!;
      rgb.push(hex(swatch.rgb()));
      ink.push(hex(swatch.ink()));
    }
    return new UserColors(hues, shades, section.trueShade(), rgb, ink);
  }

  /** Whether the app has this color. */
  has(color: ColorRef): boolean {
    return color.hue >= 0 && color.hue < this.hues.length &&
        color.shade >= 0 && color.shade < this.shades.length;
  }

  rgb(color: ColorRef): string {
    return this.#rgb[this.#index(color)] ?? '';
  }

  ink(color: ColorRef): string {
    return this.#ink[this.#index(color)] ?? '';
  }

  /** "Blue lighter", or "Blue" for a true color. */
  label(color: ColorRef): string {
    const shade = this.shades[color.shade] ?? '';
    const hue = this.hues[color.hue] ?? '';
    return shade === '' ? hue : `${hue} ${shade}`;
  }

  /** How a line of this color and style is drawn, or null for no color. */
  look(color: ColorRef|null, style: view.UserColorStyle): Look|null {
    if (color === null || !this.has(color)) {
      return null;
    }
    return {
      rgb: this.rgb(color),
      ink: this.ink(color),
      highlight: style === view.UserColorStyle.Highlight,
    };
  }

  #index(color: ColorRef): number {
    return color.shade * this.hues.length + color.hue;
  }
}
