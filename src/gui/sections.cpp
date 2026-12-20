#include "gui/sections.hpp"

#include <algorithm>
#include <cctype>
#include <optional>

namespace sections {

namespace {

constexpr std::string_view PREFIX = "section.";

std::optional<bool> parseState(std::string_view text) {
	if (text == "open" || text == "on" || text == "true" || text == "1") {
		return true;
	}
	if (text == "closed" || text == "off" || text == "false" || text == "0") {
		return false;
	}
	return std::nullopt;
}

} // namespace

std::string slug(std::string_view title) {
	std::string id;
	bool gap = false;
	for (char c : title) {
		auto u = static_cast<unsigned char>(c);
		if (std::isalnum(u)) {
			if (gap && !id.empty()) {
				id += '_';
			}
			id += static_cast<char>(std::tolower(u));
			gap = false;
		} else {
			gap = true;
		}
	}
	return id;
}

std::string key(std::string_view tab, std::string_view id) {
	std::string k(PREFIX);
	k += tab;
	k += '.';
	k += id;
	return k;
}

bool defaultOpen(std::string_view key) {
	return key.ends_with(".complexity") ? false : DEFAULT_OPEN;
}

bool Store::open(std::string_view key) const {
	if (auto it = states_.find(key); it != states_.end()) {
		return it->second;
	}
	std::optional<std::string> text = loaded_.get(key);
	std::optional<bool> state = text ? parseState(*text) : std::nullopt;
	return state.value_or(defaultOpen(key));
}

void Store::set(std::string_view key, bool open) {
	states_.insert_or_assign(std::string(key), open);
}

void Store::setAll(const std::vector<std::string>& keys, bool open) {
	for (const std::string& k : keys) {
		set(k, open);
	}
}

bool Store::anyOpen(const std::vector<std::string>& keys) const {
	return std::ranges::any_of(keys, [this](const std::string& k) { return open(k); });
}

void Store::load(const Settings& settings) {
	loaded_ = settings;
	states_.clear();
}

void Store::save(Settings& settings) const {
	for (const auto& [k, open] : states_) {
		settings.set(k, open ? "open" : "closed");
	}
}

bool isOption(std::string_view name) {
	if (!name.starts_with(PREFIX)) {
		return false;
	}
	// section.<tab>.<id>: two non-empty parts
	std::string_view rest = name.substr(PREFIX.size());
	std::size_t dot = rest.find('.');
	return dot != std::string_view::npos && dot > 0 && dot + 1 < rest.size() &&
	       rest.find('.', dot + 1) == std::string_view::npos;
}

bool setOption(Store& store, std::string_view name, std::string_view value) {
	std::optional<bool> state = parseState(value);
	if (!isOption(name) || !state) {
		return false;
	}
	store.set(name, *state);
	return true;
}

float Fold::step(bool open, float dt, bool reduced) {
	float target = open ? 1.f : 0.f;
	if (reduced) {
		tween_.jump(target);
	} else {
		tween_.retarget(target);
		tween_.step(dt);
	}
	return tween_.value();
}

} // namespace sections
