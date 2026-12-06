#include "core/gif_writer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <unordered_map>

namespace {

using Bytes = std::vector<std::uint8_t>;

void put16(Bytes& out, int value) {
	out.push_back(static_cast<std::uint8_t>(value & 0xff));
	out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xff));
}

std::uint32_t rgbAt(std::span<const std::uint8_t> pixels, std::size_t i, std::size_t stride) {
	return static_cast<std::uint32_t>(pixels[i * stride]) << 16 |
	       static_cast<std::uint32_t>(pixels[i * stride + 1]) << 8 | pixels[i * stride + 2];
}

// Writes codes of a growing width, least significant bit first, as GIF wants them
class BitWriter {
public:
	void write(int code, int bits) {
		buffer_ |= static_cast<std::uint32_t>(code) << count_;
		count_ += bits;
		while (count_ >= 8) {
			bytes_.push_back(static_cast<std::uint8_t>(buffer_ & 0xff));
			buffer_ >>= 8;
			count_ -= 8;
		}
	}
	Bytes finish() {
		if (count_ > 0) {
			bytes_.push_back(static_cast<std::uint8_t>(buffer_ & 0xff));
		}
		return std::move(bytes_);
	}

private:
	Bytes bytes_;
	std::uint32_t buffer_ = 0;
	int count_ = 0;
};

struct Palette {
	std::vector<std::uint32_t> colours; // 0xRRGGBB
	int bits = 1;                       // the colour table holds 2^bits entries
};

// Palette indices for the pixels of one frame rectangle: exact if it has 256 colours or fewer,
// otherwise 256 colours from a median cut at 5 bits per channel, each pixel mapped to the nearest
Palette choosePalette(const std::vector<std::uint32_t>& pixels, Bytes& indices) {
	Palette palette;
	indices.resize(pixels.size());
	std::unordered_map<std::uint32_t, std::uint8_t> exact;
	for (std::uint32_t pixel : pixels) {
		if (exact.size() > 256) {
			break;
		}
		exact.try_emplace(pixel, static_cast<std::uint8_t>(exact.size()));
	}
	if (exact.size() <= 256) {
		palette.colours.resize(exact.size());
		for (const auto& [colour, index] : exact) {
			palette.colours[index] = colour;
		}
		for (std::size_t i = 0; i < pixels.size(); i++) {
			indices[i] = exact[pixels[i]];
		}
	} else {
		constexpr int BUCKETS = 1 << 15;
		auto bucketOf = [](std::uint32_t c) {
			return static_cast<int>((c >> 9 & 0x7c00) | (c >> 6 & 0x3e0) | (c >> 3 & 0x1f));
		};
		std::vector<long long> count(BUCKETS);
		std::vector<std::array<long long, 3>> sum(BUCKETS);
		for (std::uint32_t pixel : pixels) {
			int b = bucketOf(pixel);
			count[static_cast<std::size_t>(b)]++;
			auto& s = sum[static_cast<std::size_t>(b)];
			s[0] += pixel >> 16 & 0xff;
			s[1] += pixel >> 8 & 0xff;
			s[2] += pixel & 0xff;
		}
		// Median cut: split the box of colours with the widest channel at its median until there are 256
		struct Entry {
			std::array<int, 3> channel; // 5 bits each
			std::size_t bucket;
		};
		std::vector<Entry> entries;
		for (std::size_t b = 0; b < BUCKETS; b++) {
			if (count[b] > 0) {
				int key = static_cast<int>(b);
				entries.push_back({{key >> 10 & 31, key >> 5 & 31, key & 31}, b});
			}
		}
		struct Box {
			std::size_t begin;
			std::size_t end;
		};
		auto widest = [&](const Box& box, int& axis) {
			std::array<int, 3> lo{31, 31, 31};
			std::array<int, 3> hi{0, 0, 0};
			for (std::size_t i = box.begin; i < box.end; i++) {
				for (std::size_t c = 0; c < 3; c++) {
					lo[c] = std::min(lo[c], entries[i].channel[c]);
					hi[c] = std::max(hi[c], entries[i].channel[c]);
				}
			}
			axis = 0;
			for (int c = 1; c < 3; c++) {
				if (hi[static_cast<std::size_t>(c)] - lo[static_cast<std::size_t>(c)] >
				    hi[static_cast<std::size_t>(axis)] - lo[static_cast<std::size_t>(axis)]) {
					axis = c;
				}
			}
			return hi[static_cast<std::size_t>(axis)] - lo[static_cast<std::size_t>(axis)];
		};
		std::vector<Box> boxes{{0, entries.size()}};
		while (boxes.size() < 256) {
			int bestWidth = 0;
			int bestAxis = 0;
			std::size_t best = boxes.size();
			for (std::size_t k = 0; k < boxes.size(); k++) {
				int axis = 0;
				int width = boxes[k].end - boxes[k].begin > 1 ? widest(boxes[k], axis) : 0;
				if (width > bestWidth) {
					bestWidth = width;
					bestAxis = axis;
					best = k;
				}
			}
			if (best == boxes.size()) {
				break; // every box is one colour
			}
			Box box = boxes[best];
			auto first = entries.begin() + static_cast<std::ptrdiff_t>(box.begin);
			auto last = entries.begin() + static_cast<std::ptrdiff_t>(box.end);
			auto axis = static_cast<std::size_t>(bestAxis);
			std::sort(first, last,
			          [axis](const Entry& x, const Entry& y) { return x.channel[axis] < y.channel[axis]; });
			long long total = 0;
			for (std::size_t i = box.begin; i < box.end; i++) {
				total += count[entries[i].bucket];
			}
			long long seen = 0;
			std::size_t split = box.begin + 1;
			for (std::size_t i = box.begin; i + 1 < box.end; i++) {
				seen += count[entries[i].bucket];
				split = i + 1;
				if (2 * seen >= total) {
					break;
				}
			}
			boxes[best] = {box.begin, split};
			boxes.push_back({split, box.end});
		}
		for (const Box& box : boxes) {
			std::array<long long, 3> total{};
			long long n = 0;
			for (std::size_t i = box.begin; i < box.end; i++) {
				std::size_t b = entries[i].bucket;
				n += count[b];
				for (std::size_t c = 0; c < 3; c++) {
					total[c] += sum[b][c];
				}
			}
			palette.colours.push_back(static_cast<std::uint32_t>(total[0] / n) << 16 |
			                          static_cast<std::uint32_t>(total[1] / n) << 8 |
			                          static_cast<std::uint32_t>(total[2] / n));
		}
		std::vector<int> nearest(BUCKETS, -1);
		for (std::size_t i = 0; i < pixels.size(); i++) {
			auto b = static_cast<std::size_t>(bucketOf(pixels[i]));
			if (nearest[b] < 0) {
				int r = static_cast<int>(pixels[i] >> 16 & 0xff);
				int g = static_cast<int>(pixels[i] >> 8 & 0xff);
				int bl = static_cast<int>(pixels[i] & 0xff);
				int best = 0;
				int bestDistance = 1 << 30;
				for (int k = 0; k < static_cast<int>(palette.colours.size()); k++) {
					std::uint32_t c = palette.colours[static_cast<std::size_t>(k)];
					int dr = r - static_cast<int>(c >> 16 & 0xff);
					int dg = g - static_cast<int>(c >> 8 & 0xff);
					int db = bl - static_cast<int>(c & 0xff);
					int distance = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
					if (distance < bestDistance) {
						bestDistance = distance;
						best = k;
					}
				}
				nearest[b] = best;
			}
			indices[i] = static_cast<std::uint8_t>(nearest[b]);
		}
	}
	while ((1 << palette.bits) < static_cast<int>(palette.colours.size())) {
		palette.bits++;
	}
	return palette;
}

} // namespace

GifWriter::GifWriter(const std::filesystem::path& file, int width, int height)
    : out_(file, std::ios::binary), width_(width), height_(height) {
	Bytes header{'G', 'I', 'F', '8', '9', 'a'};
	put16(header, width);
	put16(header, height);
	header.insert(header.end(), {0x00, 0x00, 0x00}); // no global colour table
	// Netscape extension: loop forever
	header.insert(header.end(), {0x21, 0xff, 0x0b, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0',
	                             0x03, 0x01, 0x00, 0x00, 0x00});
	out_.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
}

void GifWriter::addFrame(std::span<const std::uint8_t> rgba, int delay) {
	auto size = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
	if (!ok() || rgba.size() < size * 4) {
		out_.setstate(std::ios::failbit);
		return;
	}
	std::vector<std::uint8_t> rgb(size * 3);
	for (std::size_t i = 0; i < size; i++) {
		std::copy_n(rgba.begin() + static_cast<std::ptrdiff_t>(i * 4), 3,
		            rgb.begin() + static_cast<std::ptrdiff_t>(i * 3));
	}
	// The rectangle that changed since the previous frame (all of the first frame)
	int left = 0;
	int top = 0;
	int right = width_ - 1;
	int bottom = height_ - 1;
	if (!previous_.empty()) {
		left = width_;
		top = height_;
		right = -1;
		bottom = -1;
		for (int y = 0; y < height_; y++) {
			for (int x = 0; x < width_; x++) {
				auto i = static_cast<std::size_t>(y * width_ + x) * 3;
				if (!std::equal(rgb.begin() + static_cast<std::ptrdiff_t>(i),
				                rgb.begin() + static_cast<std::ptrdiff_t>(i + 3),
				                previous_.begin() + static_cast<std::ptrdiff_t>(i))) {
					left = std::min(left, x);
					right = std::max(right, x);
					top = std::min(top, y);
					bottom = std::max(bottom, y);
				}
			}
		}
		if (right < 0) {
			left = right = top = bottom = 0; // nothing changed: one unchanged pixel carries the delay
		}
	}
	int w = right - left + 1;
	int h = bottom - top + 1;
	std::vector<std::uint32_t> pixels;
	pixels.reserve(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
	for (int y = top; y <= bottom; y++) {
		for (int x = left; x <= right; x++) {
			pixels.push_back(rgbAt(rgb,
			                       static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
			                           static_cast<std::size_t>(x),
			                       3));
		}
	}
	Bytes indices;
	Palette palette = choosePalette(pixels, indices);

	Bytes block;
	// Graphic control extension: keep the previous frame under this one, the delay
	block.insert(block.end(), {0x21, 0xf9, 0x04, 0x04});
	put16(block, std::clamp(delay, 0, 65535));
	block.insert(block.end(), {0x00, 0x00});
	// Image descriptor with a local colour table
	block.push_back(0x2c);
	put16(block, left);
	put16(block, top);
	put16(block, w);
	put16(block, h);
	block.push_back(static_cast<std::uint8_t>(0x80 | (palette.bits - 1)));
	for (int i = 0; i < (1 << palette.bits); i++) {
		std::uint32_t c =
		    i < static_cast<int>(palette.colours.size()) ? palette.colours[static_cast<std::size_t>(i)] : 0;
		block.insert(block.end(),
		             {static_cast<std::uint8_t>(c >> 16 & 0xff), static_cast<std::uint8_t>(c >> 8 & 0xff),
		              static_cast<std::uint8_t>(c & 0xff)});
	}
	Bytes data = compress(indices, std::max(2, palette.bits));
	block.insert(block.end(), data.begin(), data.end());
	out_.write(reinterpret_cast<const char*>(block.data()), static_cast<std::streamsize>(block.size()));
	previous_ = std::move(rgb);
	frames_++;
}

bool GifWriter::finish() {
	out_.put(0x3b);
	out_.close();
	return !out_.fail();
}

Bytes GifWriter::compress(std::span<const std::uint8_t> indices, int minCodeSize) {
	constexpr int MAX_CODE = 4095;
	const int clear = 1 << minCodeSize;
	const int end = clear + 1;
	// The code table as a trie: first child and next sibling of each code, and its last byte
	std::array<int, MAX_CODE + 1> child{};
	std::array<int, MAX_CODE + 1> sibling{};
	std::array<std::uint8_t, MAX_CODE + 1> last{};
	int codeSize = minCodeSize + 1;
	int maxCode = end;
	auto reset = [&] {
		child.fill(-1);
		codeSize = minCodeSize + 1;
		maxCode = end;
	};
	reset();
	BitWriter bits;
	bits.write(clear, codeSize);
	if (!indices.empty()) {
		int prefix = indices[0];
		for (std::size_t i = 1; i < indices.size(); i++) {
			std::uint8_t next = indices[i];
			int code = child[static_cast<std::size_t>(prefix)];
			while (code >= 0 && last[static_cast<std::size_t>(code)] != next) {
				code = sibling[static_cast<std::size_t>(code)];
			}
			if (code >= 0) {
				prefix = code;
				continue;
			}
			bits.write(prefix, codeSize);
			int added = ++maxCode;
			last[static_cast<std::size_t>(added)] = next;
			child[static_cast<std::size_t>(added)] = -1;
			sibling[static_cast<std::size_t>(added)] = child[static_cast<std::size_t>(prefix)];
			child[static_cast<std::size_t>(prefix)] = added;
			if (maxCode >= (1 << codeSize)) {
				codeSize++;
			}
			if (maxCode == MAX_CODE) {
				bits.write(clear, codeSize);
				reset();
			}
			prefix = next;
		}
		bits.write(prefix, codeSize);
	}
	bits.write(end, codeSize);
	Bytes packed = bits.finish();

	Bytes out;
	out.push_back(static_cast<std::uint8_t>(minCodeSize));
	for (std::size_t i = 0; i < packed.size(); i += 255) {
		std::size_t n = std::min<std::size_t>(255, packed.size() - i);
		out.push_back(static_cast<std::uint8_t>(n));
		out.insert(out.end(), packed.begin() + static_cast<std::ptrdiff_t>(i),
		           packed.begin() + static_cast<std::ptrdiff_t>(i + n));
	}
	out.push_back(0);
	return out;
}
