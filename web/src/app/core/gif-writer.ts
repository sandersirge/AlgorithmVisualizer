// Writes an animated GIF one frame at a time (an encoder of its own: no image library needed), as
// in the desktop app (inc/core/gif_writer.hpp). Each frame gets its own palette of up to 256
// colours, chosen from that frame's pixels (exact when the frame has 256 colours or fewer, as the
// app's flat drawings mostly do), and only the rectangle that changed since the previous frame is
// stored, so long recordings stay small.

/** A byte array that grows as bytes are added (doubling, so appends are cheap on average) */
class ByteBuffer {
  private data = new Uint8Array(1024);
  private size = 0;

  get length(): number {
    return this.size;
  }

  push(...values: number[]): void {
    this.reserve(values.length);
    for (const value of values) this.data[this.size++] = value;
  }

  append(bytes: Uint8Array): void {
    this.reserve(bytes.length);
    this.data.set(bytes, this.size);
    this.size += bytes.length;
  }

  put16(value: number): void {
    this.push(value & 0xff, (value >> 8) & 0xff);
  }

  /** A copy of the bytes written so far */
  bytes(): Uint8Array {
    return this.data.slice(0, this.size);
  }

  private reserve(extra: number): void {
    if (this.size + extra <= this.data.length) return;
    let capacity = this.data.length * 2;
    while (capacity < this.size + extra) capacity *= 2;
    const grown = new Uint8Array(capacity);
    grown.set(this.data.subarray(0, this.size));
    this.data = grown;
  }
}

// Writes codes of a growing width, least significant bit first, as GIF wants them
class BitWriter {
  private readonly out = new ByteBuffer();
  private buffer = 0;
  private count = 0;

  write(code: number, bits: number): void {
    // At most 7 bits wait plus 12 new ones: fits in 32 bits
    this.buffer |= code << this.count;
    this.count += bits;
    while (this.count >= 8) {
      this.out.push(this.buffer & 0xff);
      this.buffer >>>= 8;
      this.count -= 8;
    }
  }

  finish(): Uint8Array {
    if (this.count > 0) this.out.push(this.buffer & 0xff);
    return this.out.bytes();
  }
}

interface Palette {
  colours: number[]; // 0xRRGGBB
  bits: number; // the colour table holds 2^bits entries
}

// Palette indices for the pixels of one frame rectangle: exact if it has 256 colours or fewer,
// otherwise 256 colours from a median cut at 5 bits per channel, each pixel mapped to the nearest
function choosePalette(pixels: Uint32Array, indices: Uint8Array): Palette {
  const palette: Palette = { colours: [], bits: 1 };
  const exact = new Map<number, number>();
  for (const pixel of pixels) {
    if (exact.size > 256) break;
    if (!exact.has(pixel)) exact.set(pixel, exact.size);
  }
  if (exact.size <= 256) {
    palette.colours = new Array<number>(exact.size);
    for (const [colour, index] of exact) palette.colours[index] = colour;
    for (let i = 0; i < pixels.length; i++) indices[i] = exact.get(pixels[i])!;
  } else {
    const BUCKETS = 1 << 15;
    const bucketOf = (c: number) => ((c >> 9) & 0x7c00) | ((c >> 6) & 0x3e0) | ((c >> 3) & 0x1f);
    // Plain numbers are exact far past any frame size, so no 64-bit sums are needed
    const count = new Float64Array(BUCKETS);
    const sum = new Float64Array(BUCKETS * 3);
    for (const pixel of pixels) {
      const b = bucketOf(pixel);
      count[b]++;
      sum[b * 3] += (pixel >> 16) & 0xff;
      sum[b * 3 + 1] += (pixel >> 8) & 0xff;
      sum[b * 3 + 2] += pixel & 0xff;
    }
    // Median cut: split the box of colours with the widest channel at its median until there are 256
    interface Entry {
      channel: [number, number, number]; // 5 bits each
      bucket: number;
    }
    const entries: Entry[] = [];
    for (let b = 0; b < BUCKETS; b++) {
      if (count[b] > 0)
        entries.push({ channel: [(b >> 10) & 31, (b >> 5) & 31, b & 31], bucket: b });
    }
    interface Box {
      begin: number;
      end: number;
    }
    // The widest channel of a box and its width
    const widest = (box: Box): [number, number] => {
      const lo = [31, 31, 31];
      const hi = [0, 0, 0];
      for (let i = box.begin; i < box.end; i++) {
        for (let c = 0; c < 3; c++) {
          lo[c] = Math.min(lo[c], entries[i].channel[c]);
          hi[c] = Math.max(hi[c], entries[i].channel[c]);
        }
      }
      let axis = 0;
      for (let c = 1; c < 3; c++) {
        if (hi[c] - lo[c] > hi[axis] - lo[axis]) axis = c;
      }
      return [axis, hi[axis] - lo[axis]];
    };
    const boxes: Box[] = [{ begin: 0, end: entries.length }];
    while (boxes.length < 256) {
      let bestWidth = 0;
      let bestAxis = 0;
      let best = boxes.length;
      for (let k = 0; k < boxes.length; k++) {
        const [axis, width] = boxes[k].end - boxes[k].begin > 1 ? widest(boxes[k]) : [0, 0];
        if (width > bestWidth) {
          bestWidth = width;
          bestAxis = axis;
          best = k;
        }
      }
      if (best === boxes.length) break; // every box is one colour
      const box = boxes[best];
      const sorted = entries
        .slice(box.begin, box.end)
        .sort((x, y) => x.channel[bestAxis] - y.channel[bestAxis]);
      entries.splice(box.begin, sorted.length, ...sorted);
      let total = 0;
      for (let i = box.begin; i < box.end; i++) total += count[entries[i].bucket];
      let seen = 0;
      let split = box.begin + 1;
      for (let i = box.begin; i + 1 < box.end; i++) {
        seen += count[entries[i].bucket];
        split = i + 1;
        if (2 * seen >= total) break;
      }
      boxes[best] = { begin: box.begin, end: split };
      boxes.push({ begin: split, end: box.end });
    }
    for (const box of boxes) {
      const total = [0, 0, 0];
      let n = 0;
      for (let i = box.begin; i < box.end; i++) {
        const b = entries[i].bucket;
        n += count[b];
        for (let c = 0; c < 3; c++) total[c] += sum[b * 3 + c];
      }
      // Integer division, as in the C++
      palette.colours.push(
        ((Math.floor(total[0] / n) << 16) |
          (Math.floor(total[1] / n) << 8) |
          Math.floor(total[2] / n)) >>>
          0,
      );
    }
    const nearest = new Int32Array(BUCKETS).fill(-1);
    for (let i = 0; i < pixels.length; i++) {
      const b = bucketOf(pixels[i]);
      if (nearest[b] < 0) {
        const r = (pixels[i] >> 16) & 0xff;
        const g = (pixels[i] >> 8) & 0xff;
        const bl = pixels[i] & 0xff;
        let best = 0;
        let bestDistance = 1 << 30;
        for (let k = 0; k < palette.colours.length; k++) {
          const c = palette.colours[k];
          const dr = r - ((c >> 16) & 0xff);
          const dg = g - ((c >> 8) & 0xff);
          const db = bl - (c & 0xff);
          const distance = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
          if (distance < bestDistance) {
            bestDistance = distance;
            best = k;
          }
        }
        nearest[b] = best;
      }
      indices[i] = nearest[b];
    }
  }
  while (1 << palette.bits < palette.colours.length) palette.bits++;
  return palette;
}

export class GifWriter {
  private readonly out = new ByteBuffer();
  private readonly width: number;
  private readonly height: number;
  private count = 0;
  private previous: Uint8Array | null = null; // RGB of the frame shown now
  private finished = false;

  /** Starts the file with the header */
  constructor(width: number, height: number) {
    this.width = width;
    this.height = height;
    this.out.push(...[...'GIF89a'].map((c) => c.charCodeAt(0)));
    this.out.put16(width);
    this.out.put16(height);
    this.out.push(0x00, 0x00, 0x00); // no global colour table
    // Netscape extension: loop forever
    this.out.push(0x21, 0xff, 0x0b, ...[...'NETSCAPE2.0'].map((c) => c.charCodeAt(0)));
    this.out.push(0x03, 0x01, 0x00, 0x00, 0x00);
  }

  get frames(): number {
    return this.count;
  }

  /**
   * rgba: width * height * 4 bytes, rows top to bottom (alpha is ignored).
   * delay: how long the frame shows, in hundredths of a second.
   */
  addFrame(rgba: Uint8ClampedArray | Uint8Array, delay: number): void {
    const { width, height } = this;
    const size = width * height;
    if (this.finished) throw new Error('GifWriter: frame added after finish()');
    if (rgba.length < size * 4) {
      throw new RangeError(`GifWriter: frame has ${rgba.length} bytes, needs ${size * 4}`);
    }
    const rgb = new Uint8Array(size * 3);
    for (let i = 0; i < size; i++) {
      rgb[i * 3] = rgba[i * 4];
      rgb[i * 3 + 1] = rgba[i * 4 + 1];
      rgb[i * 3 + 2] = rgba[i * 4 + 2];
    }
    // The rectangle that changed since the previous frame (all of the first frame)
    let left = 0;
    let top = 0;
    let right = width - 1;
    let bottom = height - 1;
    const previous = this.previous;
    if (previous) {
      left = width;
      top = height;
      right = -1;
      bottom = -1;
      for (let y = 0; y < height; y++) {
        for (let x = 0; x < width; x++) {
          const i = (y * width + x) * 3;
          if (
            rgb[i] !== previous[i] ||
            rgb[i + 1] !== previous[i + 1] ||
            rgb[i + 2] !== previous[i + 2]
          ) {
            left = Math.min(left, x);
            right = Math.max(right, x);
            top = Math.min(top, y);
            bottom = Math.max(bottom, y);
          }
        }
      }
      if (right < 0) {
        left = right = top = bottom = 0; // nothing changed: one unchanged pixel carries the delay
      }
    }
    const w = right - left + 1;
    const h = bottom - top + 1;
    const pixels = new Uint32Array(w * h);
    let p = 0;
    for (let y = top; y <= bottom; y++) {
      for (let x = left; x <= right; x++) {
        const i = (y * width + x) * 3;
        pixels[p++] = (rgb[i] << 16) | (rgb[i + 1] << 8) | rgb[i + 2];
      }
    }
    const indices = new Uint8Array(pixels.length);
    const palette = choosePalette(pixels, indices);

    // Graphic control extension: keep the previous frame under this one, the delay
    this.out.push(0x21, 0xf9, 0x04, 0x04);
    this.out.put16(Math.min(Math.max(Math.round(delay), 0), 65535));
    this.out.push(0x00, 0x00);
    // Image descriptor with a local colour table
    this.out.push(0x2c);
    this.out.put16(left);
    this.out.put16(top);
    this.out.put16(w);
    this.out.put16(h);
    this.out.push(0x80 | (palette.bits - 1));
    for (let i = 0; i < 1 << palette.bits; i++) {
      const c = i < palette.colours.length ? palette.colours[i] : 0;
      this.out.push((c >> 16) & 0xff, (c >> 8) & 0xff, c & 0xff);
    }
    this.out.append(GifWriter.compress(indices, Math.max(2, palette.bits)));
    this.previous = rgb;
    this.count++;
  }

  /** Writes the end of the file and returns the whole file. Later calls return it again. */
  finish(): Uint8Array {
    if (!this.finished) {
      this.out.push(0x3b);
      this.finished = true;
    }
    return this.out.bytes();
  }

  /**
   * LZW-compresses palette indices as GIF image data (the code size byte, sub-blocks, terminator).
   * Exposed for the tests.
   */
  static compress(indices: Uint8Array, minCodeSize: number): Uint8Array {
    const MAX_CODE = 4095;
    const clear = 1 << minCodeSize;
    const end = clear + 1;
    // The code table as a trie: first child and next sibling of each code, and its last byte
    const child = new Int32Array(MAX_CODE + 1);
    const sibling = new Int32Array(MAX_CODE + 1);
    const last = new Uint8Array(MAX_CODE + 1);
    let codeSize = minCodeSize + 1;
    let maxCode = end;
    const reset = () => {
      child.fill(-1);
      codeSize = minCodeSize + 1;
      maxCode = end;
    };
    reset();
    const bits = new BitWriter();
    bits.write(clear, codeSize);
    if (indices.length > 0) {
      let prefix = indices[0];
      for (let i = 1; i < indices.length; i++) {
        const next = indices[i];
        let code = child[prefix];
        while (code >= 0 && last[code] !== next) code = sibling[code];
        if (code >= 0) {
          prefix = code;
          continue;
        }
        bits.write(prefix, codeSize);
        const added = ++maxCode;
        last[added] = next;
        child[added] = -1;
        sibling[added] = child[prefix];
        child[prefix] = added;
        if (maxCode >= 1 << codeSize) codeSize++;
        if (maxCode === MAX_CODE) {
          bits.write(clear, codeSize);
          reset();
        }
        prefix = next;
      }
      bits.write(prefix, codeSize);
    }
    bits.write(end, codeSize);
    const packed = bits.finish();

    const out = new ByteBuffer();
    out.push(minCodeSize);
    for (let i = 0; i < packed.length; i += 255) {
      const n = Math.min(255, packed.length - i);
      out.push(n);
      out.append(packed.subarray(i, i + n));
    }
    out.push(0);
    return out.bytes();
  }
}
