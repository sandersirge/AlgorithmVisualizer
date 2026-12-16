#include "gui/sound.hpp"

#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Audio/SoundChannel.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

namespace sound {

double pitch(double fraction) {
	return LOWEST_HZ * std::pow(HIGHEST_HZ / LOWEST_HZ, std::clamp(fraction, 0.0, 1.0));
}

double toneSeconds(double speed) {
	return std::clamp(1.0 / std::max(speed, 1e-3), SHORTEST_TONE, LONGEST_TONE);
}

double envelope(double t, double length) {
	if (t <= 0.0 || t >= length) {
		return 0.0;
	}
	double attack = std::min(ATTACK, length / 2.0);
	return t < attack ? t / attack : (length - t) / (length - attack);
}

std::optional<double> toneFraction(const Event& event, const SortState& after, int lo, int hi) {
	auto at = [](const std::vector<int>& values, int i) -> std::optional<double> {
		if (i < 0 || static_cast<std::size_t>(i) >= values.size()) {
			return std::nullopt;
		}
		return values[static_cast<std::size_t>(i)];
	};
	std::optional<double> value;
	switch (event.type) {
	case EventType::Compare:
		value = at(event.flags & operand::AUX_A ? after.aux : after.values, event.a);
		break;
	case EventType::Swap:
		value = at(after.values, event.a);
		break;
	case EventType::Set:
	case EventType::AuxSet:
		value = static_cast<double>(event.value);
		break;
	case EventType::CountSet:
		// Counters have no value of their own: the key (digit, bucket) sets the pitch
		if (event.a < 0 || after.counts.size() < 2) {
			return std::nullopt;
		}
		return std::clamp(static_cast<double>(event.a) / static_cast<double>(after.counts.size() - 1), 0.0,
		                  1.0);
	default:
		return std::nullopt;
	}
	if (!value) {
		return std::nullopt;
	}
	if (hi <= lo) {
		return 0.5;
	}
	return std::clamp((*value - lo) / static_cast<double>(hi - lo), 0.0, 1.0);
}

std::optional<double> newestTone(std::span<const Event> applied, const SortState& after, int lo, int hi) {
	for (auto event = applied.rbegin(); event != applied.rend(); ++event) {
		if (auto fraction = toneFraction(*event, after, lo, hi)) {
			return fraction;
		}
	}
	return std::nullopt;
}

bool audibleAdvance(std::size_t from, std::size_t to, bool playing, double speed, double seconds) {
	if (to <= from) {
		return false;
	}
	double steps = static_cast<double>(to - from);
	return steps == 1.0 || (playing && steps <= speed * seconds + 2.0);
}

std::vector<double> sweep(std::span<const int> values, int lo, int hi) {
	std::vector<double> fractions;
	if (values.empty()) {
		return fractions;
	}
	std::size_t count = std::min<std::size_t>(values.size(), SWEEP_TONES);
	for (std::size_t k = 0; k < count; k++) {
		std::size_t i = count == 1 ? 0 : k * (values.size() - 1) / (count - 1);
		double v = values[i];
		fractions.push_back(hi <= lo ? 0.5 : std::clamp((v - lo) / static_cast<double>(hi - lo), 0.0, 1.0));
	}
	return fractions;
}

bool Throttle::admit(double now) {
	constexpr double GAP = 1.0 / MAX_TONES;
	if (now < next_) {
		return false;
	}
	// Credit for frames that came a little late, so 60 frames/s still give about MAX_TONES tones
	next_ = std::max(next_, now - GAP) + GAP;
	return true;
}

} // namespace sound

namespace {

constexpr unsigned SAMPLE_RATE = 44'100;
constexpr std::size_t VOICES = 8; // tones may overlap a little at fast playback

} // namespace

struct ToneSynth::Impl {
	struct Voice {
		sf::SoundBuffer buffer;
		std::optional<sf::Sound> sound; // made with the first buffer (an sf::Sound needs one)
	};
	std::array<Voice, VOICES> voices;
	std::size_t next = 0;
	std::vector<std::int16_t> samples;
};

ToneSynth::ToneSynth() = default;
ToneSynth::~ToneSynth() = default;

void ToneSynth::play(double hz, double seconds, int volume) {
	if (failed_ || volume <= 0 || seconds <= 0.0) {
		return;
	}
	try {
		if (!impl_) {
			impl_ = std::make_unique<Impl>();
		}
		// A free voice, else the oldest one
		Impl::Voice* voice = nullptr;
		for (std::size_t k = 0; k < VOICES && !voice; k++) {
			Impl::Voice& candidate = impl_->voices[(impl_->next + k) % VOICES];
			if (!candidate.sound || candidate.sound->getStatus() != sf::SoundSource::Status::Playing) {
				voice = &candidate;
			}
		}
		if (!voice) {
			voice = &impl_->voices[impl_->next];
		}
		impl_->next = (impl_->next + 1) % VOICES;

		auto count = static_cast<std::size_t>(seconds * SAMPLE_RATE);
		impl_->samples.resize(count);
		for (std::size_t i = 0; i < count; i++) {
			double t = static_cast<double>(i) / SAMPLE_RATE;
			double s =
			    std::sin(2.0 * std::numbers::pi * hz * t) * sound::envelope(t, seconds) * sound::AMPLITUDE;
			impl_->samples[i] = static_cast<std::int16_t>(s * 32767.0);
		}
		if (voice->sound) {
			voice->sound->stop();
		}
		if (!voice->buffer.loadFromSamples(impl_->samples.data(), count, 1, SAMPLE_RATE,
		                                   {sf::SoundChannel::Mono})) {
			return;
		}
		if (!voice->sound) {
			voice->sound.emplace(voice->buffer);
		}
		voice->sound->setVolume(static_cast<float>(std::clamp(volume, 0, 100)));
		voice->sound->play();
	} catch (...) {
		// No audio device (a headless machine): stay silent from now on
		failed_ = true;
		impl_.reset();
	}
}
