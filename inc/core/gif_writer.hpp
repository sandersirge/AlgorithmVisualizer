#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <vector>

// Writes an animated GIF one frame at a time (an encoder of its own: no image library needed).
// Each frame gets its own palette of up to 256 colours, chosen from that frame's pixels (exact when
// the frame has 256 colours or fewer, as the app's flat drawings mostly do), and only the rectangle
// that changed since the previous frame is stored, so long recordings stay small.
class GifWriter {
public:
	// Opens the file and writes the header; check ok()
	GifWriter(const std::filesystem::path& file, int width, int height);

	bool ok() const { return out_.good(); }
	int frames() const { return frames_; }

	// rgba: width * height * 4 bytes, rows top to bottom (alpha is ignored).
	// delay: how long the frame shows, in hundredths of a second.
	void addFrame(std::span<const std::uint8_t> rgba, int delay);
	// Writes the end of the file and closes it. Returns false when something could not be written.
	bool finish();

	// LZW-compresses palette indices as GIF image data (the code size byte, sub-blocks, terminator).
	// Exposed for the tests.
	static std::vector<std::uint8_t> compress(std::span<const std::uint8_t> indices, int minCodeSize);

private:
	std::ofstream out_;
	int width_;
	int height_;
	int frames_ = 0;
	std::vector<std::uint8_t> previous_; // RGB of the frame shown now
};
