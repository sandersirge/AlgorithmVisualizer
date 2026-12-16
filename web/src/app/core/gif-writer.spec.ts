// The GIF encoder: a small decoder here reads the files back, and the frames must come out as they
// went in (exactly when a frame has 256 colours or fewer, closely otherwise). Mirrors
// tests/gif_test.cpp, plus checks of the header and of the stored rectangles.
import { describe, expect, it } from 'vitest';
import { GifWriter } from './gif-writer';
import { Rng } from './random';

/** LZW decoding of GIF image data: the code size byte, sub-blocks and the terminator from pos */
function decompress(data: Uint8Array, start: number): { indices: number[]; pos: number } {
  let pos = start;
  const minCodeSize = data[pos++];
  const packed: number[] = [];
  for (let n = data[pos++]; n !== 0; n = data[pos++]) {
    for (let k = 0; k < n; k++) packed.push(data[pos + k]);
    pos += n;
  }
  const clear = 1 << minCodeSize;
  const end = clear + 1;
  let table: number[][] = [];
  let codeSize = 0;
  const reset = () => {
    table = [];
    for (let i = 0; i <= end; i++) table.push(i < clear ? [i] : []);
    codeSize = minCodeSize + 1;
  };
  reset();
  const out: number[] = [];
  let bit = 0;
  let previous = -1;
  while (bit + codeSize <= packed.length * 8) {
    let code = 0;
    for (let k = 0; k < codeSize; k++, bit++) code |= ((packed[bit >> 3] >> (bit & 7)) & 1) << k;
    if (code === clear) {
      reset();
      previous = -1;
      continue;
    }
    if (code === end) break;
    let entry: number[];
    if (code < table.length) {
      entry = table[code];
      if (previous >= 0) table.push([...table[previous], entry[0]]);
    } else {
      entry = [...table[previous], table[previous][0]];
      table.push(entry);
    }
    for (const value of entry) out.push(value);
    previous = code;
    if (table.length >= 1 << codeSize && codeSize < 12) codeSize++;
  }
  return { indices: out, pos };
}

interface Rect {
  left: number;
  top: number;
  width: number;
  height: number;
}

interface Decoded {
  valid: boolean;
  width: number;
  height: number;
  frames: Uint8Array[]; // RGB of each frame as shown (frames drawn over the previous one)
  rects: Rect[]; // where each frame's image went
  delays: number[];
  loops: boolean;
}

function decode(data: Uint8Array): Decoded {
  const gif: Decoded = {
    valid: false,
    width: 0,
    height: 0,
    frames: [],
    rects: [],
    delays: [],
    loops: false,
  };
  const text = (from: number, to: number) => String.fromCharCode(...data.subarray(from, to));
  if (data.length < 14 || text(0, 6) !== 'GIF89a') return gif;
  gif.width = data[6] | (data[7] << 8);
  gif.height = data[8] | (data[9] << 8);
  let pos = 13;
  const canvas = new Uint8Array(gif.width * gif.height * 3);
  let delay = 0;
  while (pos < data.length) {
    const block = data[pos++];
    if (block === 0x3b) {
      gif.valid = pos === data.length;
      break;
    }
    if (block === 0x21) {
      const label = data[pos++];
      if (label === 0xf9) delay = data[pos + 2] | (data[pos + 3] << 8);
      if (label === 0xff && text(pos + 1, pos + 12) === 'NETSCAPE2.0') gif.loops = true;
      for (let n = data[pos++]; n !== 0; n = data[pos++]) pos += n;
      continue;
    }
    if (block !== 0x2c) return gif;
    const left = data[pos] | (data[pos + 1] << 8);
    const top = data[pos + 2] | (data[pos + 3] << 8);
    const w = data[pos + 4] | (data[pos + 5] << 8);
    const h = data[pos + 6] | (data[pos + 7] << 8);
    const packed = data[pos + 8];
    pos += 9;
    if ((packed & 0x80) === 0) return gif; // the encoder always writes a local colour table
    const entries = 1 << ((packed & 7) + 1);
    const palette = data.subarray(pos, pos + entries * 3);
    pos += entries * 3;
    const result = decompress(data, pos);
    pos = result.pos;
    if (result.indices.length !== w * h) return gif;
    for (let y = 0; y < h; y++) {
      for (let x = 0; x < w; x++) {
        const index = result.indices[y * w + x];
        const target = ((top + y) * gif.width + left + x) * 3;
        for (let c = 0; c < 3; c++) canvas[target + c] = palette[index * 3 + c];
      }
    }
    gif.frames.push(canvas.slice());
    gif.rects.push({ left, top, width: w, height: h });
    gif.delays.push(delay);
  }
  return gif;
}

function toRgb(rgba: Uint8Array): Uint8Array {
  const rgb = new Uint8Array((rgba.length / 4) * 3);
  for (let i = 0; i < rgba.length / 4; i++) {
    for (let c = 0; c < 3; c++) rgb[i * 3 + c] = rgba[i * 4 + c];
  }
  return rgb;
}

/** A frame of a few flat colours with a moving square, like the app's drawings */
function flatFrame(width: number, height: number, t: number): Uint8Array {
  const rgba = new Uint8Array(width * height * 4);
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const i = (y * width + x) * 4;
      const square = x >= t && x < t + 5 && y >= 3 && y < 8;
      rgba[i] = square ? 240 : 30 + Math.floor(x / 7) * 10;
      rgba[i + 1] = square ? 200 : 34;
      rgba[i + 2] = square ? 60 : 40 + Math.floor(y / 5) * 9;
      rgba[i + 3] = 255;
    }
  }
  return rgba;
}

/** A smooth gradient with far more than 256 colours */
function gradient(width: number, height: number): Uint8Array {
  const rgba = new Uint8Array(width * height * 4);
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const i = (y * width + x) * 4;
      rgba[i] = x * 4;
      rgba[i + 1] = y * 4;
      rgba[i + 2] = (x + y) * 2;
      rgba[i + 3] = 255;
    }
  }
  return rgba;
}

describe('GifWriter', () => {
  it('writes the header, the loop extension and the trailer', () => {
    const gif = new GifWriter(300, 2);
    gif.addFrame(new Uint8Array(300 * 2 * 4), 1);
    const data = gif.finish();
    expect(String.fromCharCode(...data.subarray(0, 6))).toBe('GIF89a');
    expect([...data.subarray(6, 13)]).toEqual([300 & 0xff, 300 >> 8, 2, 0, 0, 0, 0]);
    expect(String.fromCharCode(...data.subarray(16, 27))).toBe('NETSCAPE2.0');
    expect(data[data.length - 1]).toBe(0x3b);
    expect(gif.finish()).toEqual(data); // finishing again changes nothing
  });

  it('round-trips few-colour frames exactly, with their delays', () => {
    const width = 37; // odd sizes on purpose
    const height = 23;
    const frames: Uint8Array[] = [];
    const gif = new GifWriter(width, height);
    expect(gif.frames).toBe(0);
    for (let t = 0; t < 6; t++) {
      frames.push(flatFrame(width, height, t * 4));
      gif.addFrame(frames[frames.length - 1], 10 + t);
    }
    frames.push(frames[frames.length - 1]); // nothing changes
    gif.addFrame(frames[frames.length - 1], 150);
    expect(gif.frames).toBe(7);

    const decoded = decode(gif.finish());
    expect(decoded.valid).toBe(true);
    expect([decoded.width, decoded.height]).toEqual([width, height]);
    expect(decoded.loops).toBe(true);
    expect(decoded.frames.length).toBe(frames.length);
    for (let i = 0; i < frames.length; i++) expect(decoded.frames[i]).toEqual(toRgb(frames[i]));
    expect(decoded.delays).toEqual([10, 11, 12, 13, 14, 15, 150]);
  });

  it('stores only the rectangle that changed', () => {
    const width = 37;
    const height = 23;
    const gif = new GifWriter(width, height);
    gif.addFrame(flatFrame(width, height, 0), 5);
    gif.addFrame(flatFrame(width, height, 4), 5); // the square moves from x 0..4 to 4..8
    gif.addFrame(flatFrame(width, height, 4), 5); // nothing changes
    const decoded = decode(gif.finish());
    expect(decoded.rects).toEqual([
      { left: 0, top: 0, width, height },
      { left: 0, top: 3, width: 9, height: 5 },
      { left: 0, top: 0, width: 1, height: 1 }, // one unchanged pixel carries the delay
    ]);
  });

  it('accepts canvas pixels and ignores alpha', () => {
    const rgba = new Uint8ClampedArray(flatFrame(8, 8, 1));
    for (let i = 3; i < rgba.length; i += 4) rgba[i] = i % 7;
    const gif = new GifWriter(8, 8);
    gif.addFrame(rgba, 3);
    const decoded = decode(gif.finish());
    expect(decoded.frames[0]).toEqual(toRgb(new Uint8Array(rgba)));
  });

  it('uses the smallest colour table and a minimum code size of 2', () => {
    const gif = new GifWriter(4, 4);
    gif.addFrame(new Uint8Array(4 * 4 * 4).fill(255), 0);
    const data = gif.finish();
    // Header 13, Netscape 19, graphic control 8, then the image descriptor
    const descriptor = 13 + 19 + 8;
    expect(data[descriptor]).toBe(0x2c);
    expect(data[descriptor + 9]).toBe(0x80); // 2 entries
    expect(data[descriptor + 10 + 6]).toBe(2); // LZW minimum code size
  });

  it('keeps more than 256 colours close', () => {
    const width = 64;
    const height = 64;
    const rgba = gradient(width, height);
    const gif = new GifWriter(width, height);
    gif.addFrame(rgba, 5);
    const data = gif.finish();
    const decoded = decode(data);
    expect(decoded.valid).toBe(true);
    expect(decoded.frames.length).toBe(1);
    expect(data[13 + 19 + 8 + 9]).toBe(0x87); // a full 256-entry table
    const rgb = toRgb(rgba);
    let worst = 0;
    for (let i = 0; i < rgb.length; i++)
      worst = Math.max(worst, Math.abs(rgb[i] - decoded.frames[0][i]));
    expect(worst).toBeLessThanOrEqual(40);
  });

  it('clamps the delay', () => {
    const gif = new GifWriter(2, 2);
    gif.addFrame(new Uint8Array(16), -5);
    gif.addFrame(new Uint8Array(16).fill(9), 100000);
    expect(decode(gif.finish()).delays).toEqual([0, 65535]);
  });

  it('rejects a frame that is too small, and frames after finish()', () => {
    const gif = new GifWriter(4, 4);
    expect(() => gif.addFrame(new Uint8Array(4 * 4 * 4 - 1), 1)).toThrow(RangeError);
    expect(gif.frames).toBe(0);
    gif.finish();
    expect(() => gif.addFrame(new Uint8Array(4 * 4 * 4), 1)).toThrow();
  });
});

describe('GifWriter.compress', () => {
  // Long streams fill the code table (4096 codes) several times over
  const rng = new Rng(7);
  for (const bits of [2, 4, 8]) {
    for (const run of [1, 3, 50]) {
      it(`round-trips ${bits}-bit codes, runs up to ${run}`, () => {
        const values: number[] = [];
        while (values.length < 30_000) {
          const value = rng.uniform(0, (1 << bits) - 1);
          const length = rng.uniform(1, run);
          for (let k = 0; k < length; k++) values.push(value);
        }
        const indices = new Uint8Array(values);
        const data = GifWriter.compress(indices, bits);
        const { indices: decoded, pos } = decompress(data, 0);
        expect(pos).toBe(data.length);
        expect(decoded).toEqual(values);
      });
    }
  }

  it('handles a single pixel and no pixels', () => {
    expect(decompress(GifWriter.compress(new Uint8Array([1]), 2), 0).indices).toEqual([1]);
    expect(decompress(GifWriter.compress(new Uint8Array(0), 2), 0).indices).toEqual([]);
  });

  it('splits the data into sub-blocks of at most 255 bytes', () => {
    const data = GifWriter.compress(
      new Uint8Array(4000).map((_, i) => (i * 37) & 0xff),
      8,
    );
    let pos = 1;
    let blocks = 0;
    for (let n = data[pos++]; n !== 0; n = data[pos++]) {
      expect(n).toBeLessThanOrEqual(255);
      pos += n;
      blocks++;
    }
    expect(blocks).toBeGreaterThan(1);
    expect(pos).toBe(data.length);
  });
});
