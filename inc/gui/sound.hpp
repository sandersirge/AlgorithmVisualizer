#pragma once

#include "core/event.hpp"
#include "core/sort_state.hpp"

#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <vector>

// The sorting tab's sound: a short tone per compare and write, its pitch from the value (low value =
// low pitch), like the classic sorting visualizers. The numbers and rules here are shared with the web
// version (web/src/app/sorting/sound.ts); the tone synthesizer (SFML Audio) is ToneSynth below.
namespace sound {

constexpr double LOWEST_HZ = 120.0;    // the smallest value
constexpr double HIGHEST_HZ = 1200.0;  // the largest value (log scale in between)
constexpr double MAX_TONES = 45.0;     // tones per second at most; fast playback plays the newest
constexpr double LONGEST_TONE = 0.10;  // seconds, slow playback and single steps
constexpr double SHORTEST_TONE = 0.03; // seconds, fast playback
constexpr double ATTACK = 0.005;       // seconds of fade-in (no click); the rest fades out
constexpr double AMPLITUDE = 0.35;     // of full scale at volume 100
constexpr int SWEEP_TONES = 48;        // the finish sweep over the sorted values: at most this many
constexpr double SWEEP_SECONDS = 1.0;  // tones, spread over this time
constexpr double SWEEP_TONE = 0.06;    // seconds each
constexpr int DEFAULT_VOLUME = 50;     // percent

// Hz for a value at `fraction` (0..1) of the value range, on a log scale
double pitch(double fraction);
// How long a tone lasts at `speed` steps per second
double toneSeconds(double speed);
// 0..1 within [0, len]: a quick linear fade-in, then a linear fade-out to 0 at the end
double envelope(double t, double length);

// Where the value an event touches lies in [lo, hi] (0..1), or nothing for an event without a tone.
// Compare: the first operand; Swap: a[a] after the swap; Set, AuxSet: the value written; CountSet:
// the counter's index within the counts. `after` is the state just after the event.
std::optional<double> toneFraction(const Event& event, const SortState& after, int lo, int hi);
// The newest tone among the events applied since the last frame (`applied`, oldest first), with
// `after` the state after the last of them (later events without a tone do not change the values)
std::optional<double> newestTone(std::span<const Event> applied, const SortState& after, int lo, int hi);
// Whether moving from step `from` to step `to` in the last frame (`seconds` long) makes a sound: a
// single step forward, or playing forward at about the playing speed. Seeking and stepping back are
// silent.
bool audibleAdvance(std::size_t from, std::size_t to, bool playing, double speed, double seconds);
// The finish sweep: fractions of evenly spaced values of the sorted array (at most SWEEP_TONES)
std::vector<double> sweep(std::span<const int> values, int lo, int hi);

// At most MAX_TONES tones per second: admit() says whether a tone may start at time `now` (seconds)
class Throttle {
public:
	bool admit(double now);
	void reset() { next_ = -std::numeric_limits<double>::infinity(); }

private:
	double next_ = -std::numeric_limits<double>::infinity();
};

} // namespace sound

// Plays short sine tones through SFML Audio (a small pool of sounds). Without an audio device it
// stays silent; nothing is created before the first tone.
class ToneSynth {
public:
	ToneSynth();
	~ToneSynth();
	ToneSynth(const ToneSynth&) = delete;
	ToneSynth& operator=(const ToneSynth&) = delete;

	// volume: 0..100
	void play(double hz, double seconds, int volume);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
	bool failed_ = false; // the audio device could not be opened: stay silent
};
