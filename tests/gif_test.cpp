// The GIF encoder: a small decoder here reads the files back, and the frames must come out as they
// went in (exactly when a frame has 256 colours or fewer, closely otherwise).
#include "check.hpp"
#include "core/gif_writer.hpp"
#include "core/random.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using test::check;

namespace {

using Bytes = std::vector<std::uint8_t>;

// LZW decoding of GIF image data: the code size byte, sub-blocks and the terminator from data[pos]
Bytes decompress(const Bytes& data, std::size_t& pos) {
	int minCodeSize = data[pos++];
	Bytes packed;
	while (int n = data[pos++]) {
		packed.insert(packed.end(), data.begin() + static_cast<std::ptrdiff_t>(pos),
		              data.begin() + static_cast<std::ptrdiff_t>(pos) + n);
		pos += static_cast<std::size_t>(n);
	}
	const int clear = 1 << minCodeSize;
	const int end = clear + 1;
	std::vector<Bytes> table;
	int codeSize = 0;
	auto reset = [&] {
		table.assign(static_cast<std::size_t>(end) + 1, {});
		for (int i = 0; i < clear; i++) {
			table[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i)};
		}
		codeSize = minCodeSize + 1;
	};
	reset();
	Bytes out;
	std::size_t bit = 0;
	int previous = -1;
	while (bit + static_cast<std::size_t>(codeSize) <= packed.size() * 8) {
		int code = 0;
		for (int k = 0; k < codeSize; k++, bit++) {
			code |= (packed[bit / 8] >> (bit % 8) & 1) << k;
		}
		if (code == clear) {
			reset();
			previous = -1;
			continue;
		}
		if (code == end) {
			break;
		}
		Bytes entry;
		if (code < static_cast<int>(table.size())) {
			entry = table[static_cast<std::size_t>(code)];
			if (previous >= 0) {
				Bytes added = table[static_cast<std::size_t>(previous)];
				added.push_back(entry[0]);
				table.push_back(added);
			}
		} else {
			entry = table[static_cast<std::size_t>(previous)];
			entry.push_back(entry[0]);
			table.push_back(entry);
		}
		out.insert(out.end(), entry.begin(), entry.end());
		previous = code;
		if (static_cast<int>(table.size()) >= (1 << codeSize) && codeSize < 12) {
			codeSize++;
		}
	}
	return out;
}

struct Decoded {
	bool valid = false;
	int width = 0;
	int height = 0;
	std::vector<Bytes> frames; // RGB of each frame as shown (frames drawn over the previous one)
	std::vector<int> delays;
	bool loops = false;
};

Decoded decode(const std::filesystem::path& file) {
	std::ifstream in(file, std::ios::binary);
	Bytes data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	Decoded gif;
	if (data.size() < 14 || std::string(data.begin(), data.begin() + 6) != "GIF89a") {
		return gif;
	}
	gif.width = data[6] | data[7] << 8;
	gif.height = data[8] | data[9] << 8;
	std::size_t pos = 13;
	Bytes canvas(static_cast<std::size_t>(gif.width * gif.height) * 3);
	int delay = 0;
	while (pos < data.size()) {
		std::uint8_t block = data[pos++];
		if (block == 0x3b) {
			gif.valid = true;
			break;
		}
		if (block == 0x21) {
			std::uint8_t label = data[pos++];
			if (label == 0xf9) {
				delay = data[pos + 2] | data[pos + 3] << 8;
			}
			if (label == 0xff &&
			    std::string(data.begin() + static_cast<std::ptrdiff_t>(pos) + 1,
			                data.begin() + static_cast<std::ptrdiff_t>(pos) + 12) == "NETSCAPE2.0") {
				gif.loops = true;
			}
			while (int n = data[pos++]) {
				pos += static_cast<std::size_t>(n);
			}
			continue;
		}
		if (block != 0x2c) {
			return gif;
		}
		int left = data[pos] | data[pos + 1] << 8;
		int top = data[pos + 2] | data[pos + 3] << 8;
		int w = data[pos + 4] | data[pos + 5] << 8;
		int h = data[pos + 6] | data[pos + 7] << 8;
		std::uint8_t packed = data[pos + 8];
		pos += 9;
		if ((packed & 0x80) == 0) {
			return gif; // the encoder always writes a local colour table
		}
		std::size_t entries = std::size_t{1} << ((packed & 7) + 1);
		Bytes palette(data.begin() + static_cast<std::ptrdiff_t>(pos),
		              data.begin() + static_cast<std::ptrdiff_t>(pos + entries * 3));
		pos += entries * 3;
		Bytes indices = decompress(data, pos);
		if (indices.size() != static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {
			return gif;
		}
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				std::size_t index = indices[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
				                            static_cast<std::size_t>(x)];
				auto target = static_cast<std::size_t>((top + y) * gif.width + left + x) * 3;
				for (std::size_t c = 0; c < 3; c++) {
					canvas[target + c] = palette[index * 3 + c];
				}
			}
		}
		gif.frames.push_back(canvas);
		gif.delays.push_back(delay);
	}
	return gif;
}

Bytes toRgb(const Bytes& rgba) {
	Bytes rgb;
	for (std::size_t i = 0; i < rgba.size(); i += 4) {
		rgb.insert(rgb.end(), rgba.begin() + static_cast<std::ptrdiff_t>(i),
		           rgba.begin() + static_cast<std::ptrdiff_t>(i) + 3);
	}
	return rgb;
}

// A frame of a few flat colours with a moving square, like the app's drawings
Bytes flatFrame(int width, int height, int t) {
	Bytes rgba(static_cast<std::size_t>(width * height) * 4);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			auto i = static_cast<std::size_t>(y * width + x) * 4;
			bool square = x >= t && x < t + 5 && y >= 3 && y < 8;
			rgba[i] = square ? 240 : static_cast<std::uint8_t>(30 + (x / 7) * 10);
			rgba[i + 1] = square ? 200 : 34;
			rgba[i + 2] = square ? 60 : static_cast<std::uint8_t>(40 + (y / 5) * 9);
			rgba[i + 3] = 255;
		}
	}
	return rgba;
}

void testRoundTrip() {
	const int width = 37; // odd sizes on purpose
	const int height = 23;
	std::filesystem::path file = std::filesystem::temp_directory_path() / "algoviz_gif_test.gif";
	std::vector<Bytes> frames;
	GifWriter gif(file, width, height);
	check(gif.ok(), "the file opens");
	for (int t = 0; t < 6; t++) {
		frames.push_back(flatFrame(width, height, t * 4));
		gif.addFrame(frames.back(), 10 + t);
	}
	frames.push_back(frames.back()); // nothing changes
	gif.addFrame(frames.back(), 150);
	check(gif.frames() == 7, "seven frames added");
	check(gif.finish(), "the file is written");

	Decoded decoded = decode(file);
	check(decoded.valid, "the file decodes");
	check(decoded.width == width && decoded.height == height, "size in the header");
	check(decoded.loops, "the animation loops");
	bool same = decoded.frames.size() == frames.size();
	for (std::size_t i = 0; same && i < frames.size(); i++) {
		same = decoded.frames[i] == toRgb(frames[i]);
	}
	check(same, "few-colour frames come back exactly");
	check(decoded.delays == std::vector<int>{10, 11, 12, 13, 14, 15, 150}, "the delays");
	std::filesystem::remove(file);
}

void testManyColours() {
	// A smooth gradient with far more than 256 colours: close, not exact
	const int width = 64;
	const int height = 64;
	Bytes rgba(static_cast<std::size_t>(width * height) * 4);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			auto i = static_cast<std::size_t>(y * width + x) * 4;
			rgba[i] = static_cast<std::uint8_t>(x * 4);
			rgba[i + 1] = static_cast<std::uint8_t>(y * 4);
			rgba[i + 2] = static_cast<std::uint8_t>((x + y) * 2);
			rgba[i + 3] = 255;
		}
	}
	std::filesystem::path file = std::filesystem::temp_directory_path() / "algoviz_gif_test2.gif";
	GifWriter gif(file, width, height);
	gif.addFrame(rgba, 5);
	check(gif.finish(), "gradient written");
	Decoded decoded = decode(file);
	check(decoded.valid && decoded.frames.size() == 1, "gradient decodes");
	if (decoded.frames.size() == 1) {
		Bytes rgb = toRgb(rgba);
		int worst = 0;
		for (std::size_t i = 0; i < rgb.size(); i++) {
			worst = std::max(worst, std::abs(static_cast<int>(rgb[i]) - decoded.frames[0][i]));
		}
		check(worst <= 40, "gradient colours stay close");
	}
	std::filesystem::remove(file);
}

void testCompress() {
	// Long streams fill the code table (4096 codes) several times over
	Rng rng(7);
	for (int bits : {2, 4, 8}) {
		for (int run : {1, 3, 50}) {
			Bytes indices;
			while (indices.size() < 60'000) {
				auto value = static_cast<std::uint8_t>(rng.uniform(0, (1 << bits) - 1));
				int length = rng.uniform(1, run);
				indices.insert(indices.end(), static_cast<std::size_t>(length), value);
			}
			Bytes data = GifWriter::compress(indices, bits);
			std::size_t pos = 0;
			check(decompress(data, pos) == indices && pos == data.size(),
			      std::format("LZW round trip: {}-bit codes, runs up to {}", bits, run));
		}
	}
	Bytes one{1};
	std::size_t pos = 0;
	check(decompress(GifWriter::compress(one, 2), pos) == one, "LZW: a single pixel");
}

} // namespace

int main() {
	testRoundTrip();
	testManyColours();
	testCompress();
	return test::report("gif_test");
}
