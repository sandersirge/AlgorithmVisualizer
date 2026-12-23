#pragma once

#include "core/call_stack.hpp"
#include "core/code.hpp"
#include "core/player.hpp"
#include "core/random.hpp"
#include "core/settings.hpp"
#include "core/step_clock.hpp"
#include "gui/caption.hpp"
#include "gui/mode.hpp"
#include "gui/playback.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What every algorithm tab shares: the player of the current run, the playback bar and its keys, the
// saved speed, breakpoints on pseudocode lines, and the info panel sections that follow a run
// (counters, the current step, the pseudocode).
template <typename State>
class PlayerMode : public Mode {
public:
	void playback() override { playback::bar(player_, timeline_, stepUnit(), pseudocode()); }
	void seek(std::size_t step) override {
		player_.seek(step);
		player_.holdAtGate();
	}
	// quiz=on: quiz mode; progress=F: the step shown is drawn F (0..1) of the way through its animation
	// (used by --screenshot --option); code=python|pseudocode: what the code box shows (all tabs);
	// breakpoint=5 or 5,9: breakpoints on these pseudocode lines (as numbered in the info panel);
	// hover_step=N: the step slider's tooltip as if the mouse was over step N
	bool setOption(std::string_view name, std::string_view value) override {
		if (name == "code") {
			ui::CodeView view{};
			if (!ui::codeViewFromId(value, view)) {
				return false;
			}
			ui::setCodeView(view);
			return true;
		}
		if (name == "breakpoint") {
			return setBreakpointLines(value);
		}
		if (name == "hover_step") {
			std::size_t step = 0;
			auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), step);
			if (error != std::errc{} || end != value.data() + value.size()) {
				return false;
			}
			timeline_.shownStep = step;
			return true;
		}
		if (name == "progress") {
			// strtod, not from_chars: floating-point from_chars needs macOS 26 (the package targets older)
			std::string text(value);
			char* end = nullptr;
			double fraction = std::strtod(text.c_str(), &end);
			if (text.empty() || end != text.c_str() + text.size() || !(fraction >= 0.0 && fraction <= 1.0)) {
				return false;
			}
			motion_.hold(fraction);
			return true;
		}
		if (name != "quiz" || (value != "on" && value != "off")) {
			return false;
		}
		quiz_ = value == "on";
		applyQuizGate();
		return true;
	}
	std::size_t step() const override { return player_.cursor(); }
	std::string exportName() const override { return std::string(algorithmId()); }
	// One line per step: its number, the pseudocode line and the caption in words. Seeks through the
	// run and comes back to the step shown.
	std::string stepLog(std::size_t maxSteps) override {
		std::size_t shown = player_.cursor();
		bool playing = player_.playing();
		player_.pause();
		std::string log = std::format("{}\n", algorithmName());
		const std::vector<std::string_view>& lines = pseudocode();
		player_.seek(0);
		log += std::format("{:>7}  {}\n", 0, plainText(captionFor(nullptr)));
		std::size_t step = 1;
		for (; step <= maxSteps; step++) {
			player_.seek(step);
			if (player_.cursor() < step) {
				break;
			}
			const Event* event = player_.current();
			std::string where(43, ' ');
			if (event && event->line >= 0 && static_cast<std::size_t>(event->line) < lines.size()) {
				std::string_view code = lines[static_cast<std::size_t>(event->line)];
				code.remove_prefix(std::min(code.find_first_not_of(' '), code.size()));
				where = std::format("line {:<3} {:<34}", event->line + 1, code);
			}
			log += std::format("{:>7}  {}  {}\n", step, where, plainText(captionFor(event)));
		}
		player_.prefetch(1);
		if (step > maxSteps && !player_.atEnd()) {
			log += std::format("(stopped after {} steps; the run goes on)\n", maxSteps);
		} else {
			log += std::format("(the run ends after {} steps)\n", step - 1);
		}
		player_.seek(shown);
		player_.holdAtGate();
		if (playing) {
			player_.play();
		}
		return log;
	}
	Caption currentCaption() const override { return captionFor(player_.current()); }
	// The run's state, step, speed, algorithm and input (tabs with other views add theirs)
	status_bar::Info status() const override {
		status_bar::Info info;
		using status_bar::State;
		info.state = player_.playing()                  ? State::Playing
		             : quiz_ && player_.waitingAtGate() ? State::Quiz
		             : player_.cursor() > 0 && player_.finished() && player_.atEnd()
		                 ? State::Finished
		                 : status_bar::restState(player_.cursor());
		info.algorithm = std::string(algorithmName());
		info.step = player_.cursor();
		info.total = player_.recorded();
		info.totalKnown = player_.finished();
		info.speed = player_.speed();
		info.input = inputSummary();
		return info;
	}

protected:
	// The input in a few words for the status bar ("30 values", "Grid 41×37")
	virtual std::string inputSummary() const { return {}; }
	// settingsPrefix: "sort", "grid", ... for the keys this class saves
	PlayerMode(std::string_view settingsPrefix, double speed) : prefix_(settingsPrefix) {
		player_.setSpeed(speed);
	}

	// The selected algorithm (for the step log and exported file names)
	virtual std::string_view algorithmId() const = 0;
	virtual std::string_view algorithmName() const = 0;
	// The selected algorithm's pseudocode (it must live as long as the program, like the registries')
	// and what one coarse step of it is ("pass", "merge", ...; empty = none)
	virtual const std::vector<std::string_view>& pseudocode() const = 0;
	virtual std::string_view stepUnit() const = 0;
	// What the current step does, in words (the caption above the drawing and in the info panel)
	virtual Caption captionFor(const Event* event) const = 0;
	// The selected algorithm's recursive functions (empty = no call stack section) and how a node
	// argument of a call is written
	virtual const std::vector<CallSignature>& callSignatures() const {
		static const std::vector<CallSignature> NONE;
		return NONE;
	}
	virtual std::string nodeName(int node) const { return std::to_string(node); }
	// Quiz mode: what an event does in a few words ("compare a[3] with a[4]"), without its outcome.
	// Events with a description are the quiz questions; empty = playback never stops there.
	virtual std::string describe(const Event& /*event*/) const { return {}; }

	// The caption of a Call or Return event (the state is the one after the event)
	Caption callCaption(const Event& event) const {
		const std::vector<CallSignature>& signatures = callSignatures();
		Frame frame = frameOf(event);
		if (frame.kind < 0 || static_cast<size_t>(frame.kind) >= signatures.size()) {
			return {};
		}
		std::string call = formatCall(signatures[static_cast<size_t>(frame.kind)], frame,
		                              [this](int node) { return nodeName(node); });
		auto depth = player_.state().frames.size();
		const sf::Color& MUTED = theme::MUTED;
		if (event.type == EventType::Call) {
			return {{"Call "}, {call, theme::COMPARE}, {std::format("   depth {}", depth), MUTED}};
		}
		return {{"Return from "},
		        {call, theme::SORTED},
		        {depth == 0 ? std::string("   back at the top") : std::format("   back to depth {}", depth),
		         MUTED}};
	}

	// Drops the run's generator, keeping the speed. Call it before replacing what the run reads.
	void stopRun() {
		double speed = player_.speed();
		player_.clear();
		player_.setSpeed(speed);
	}
	// Starts a new run at step 0, keeping the speed, and the breakpoints when the algorithm is the same
	void startRun(State initial, Generator<Event> run) {
		double speed = player_.speed();
		player_.load(std::move(initial), std::move(run));
		player_.setSpeed(speed);
		if (&pseudocode() != breakpointsFor_) {
			breakpointsFor_ = &pseudocode();
			breakpoints_.assign(pseudocode().size(), false);
		}
		player_.setBreakpoints(breakpoints_);
		applyQuizGate();
	}
	// Plays and records a few steps ahead, so the step slider soon knows the total
	void updatePlayer(double seconds) {
		bool wasPlaying = player_.playing();
		motion_.tick(seconds);
		player_.update(seconds);
		if (wasPlaying && player_.waitingAtGate()) {
			resumeAfterQuiz_ = true; // the quiz stopped playing: go on after the answer
		}
		// The last step before a pause (the end, a breakpoint) still moves at the playing speed
		syncMotion(wasPlaying);
		player_.prefetch(playback::PREFETCH_PER_FRAME);
	}
	// Tells the step clock where the player is. updatePlayer() does it; draw() calls it again, since
	// the playback bar and keys move the player after the update.
	void syncMotion(bool playing = false) {
		motion_.setEnabled(smoothMotion_);
		motion_.observe(player_.cursor(), player_.jumps(), playing || player_.playing(), player_.speed());
	}
	// The event the drawing animates now: the one just applied, or just undone when stepping back.
	// Nullptr when nothing animates (at rest, after a jump, fast playback).
	const Event* animatedEvent() const {
		if (!motion_.animating()) {
			return nullptr;
		}
		if (motion_.forward()) {
			return player_.current();
		}
		std::size_t cursor = player_.cursor();
		return cursor < player_.history().size() ? &player_.history()[cursor] : nullptr;
	}
	// The "Smooth motion" checkbox of a tab's View section
	void motionCheckbox() {
		ui::checkbox("Smooth motion", &smoothMotion_);
		ImGui::SetItemTooltip("Animate each step: bars travel, cells and nodes fade in, the path glows.\n"
		                      "Fades out at fast playback (above about %.0f steps/s) and when jumping.",
		                      StepClock::MAX_SPEED);
	}
	bool playbackKey(const sf::Event::KeyPressed& key) {
		// 1-4 answer the quiz question
		if (player_.waitingAtGate() && key.code >= sf::Keyboard::Key::Num1 &&
		    key.code <= sf::Keyboard::Key::Num4) {
			answer(static_cast<int>(key.code) - static_cast<int>(sf::Keyboard::Key::Num1));
			return true;
		}
		return playback::shortcut(player_, key, !stepUnit().empty());
	}

	// Info panel: the current step, the pseudocode (its lines toggle breakpoints when clicked), the call
	// stack and the counters (the step count is added). The tabs draw the rest below: the quiz, their
	// complexity. The web app's panels have the same order.
	void progressSections(std::vector<std::pair<std::string, std::string>> counters) {
		if (ui::beginSection("Current step")) {
			ui::stepCard(captionFor(player_.current()));
			ui::endSection();
		}
		if (ui::beginSection("Pseudocode")) {
			codeContent();
			ui::endSection();
		}

		hoveredFrame_ = -1;
		const std::vector<CallSignature>& signatures = callSignatures();
		if (!signatures.empty() && ui::beginSection("Call stack")) {
			const std::vector<Frame>& frames = player_.state().frames;
			std::vector<std::string> rows;
			rows.reserve(frames.size());
			for (const Frame& frame : frames) {
				rows.push_back(formatCall(signatures[static_cast<size_t>(frame.kind)], frame,
				                          [this](int node) { return nodeName(node); }));
			}
			hoveredFrame_ = ui::callStack(rows);
			ui::endSection();
		}

		if (ui::beginSection("Counters")) {
			counters.emplace_back("step", std::format("{} / {}{}", player_.cursor(), player_.recorded(),
			                                          player_.finished() ? "" : "+"));
			ui::stats(counters);
			ui::endSection();
		}
	}

	// The pseudocode, or (when the algorithm has one) its Python code with the same step highlighted
	void codeContent() {
		const CodeSnippet* code = findCode(algorithmId());
		if (code) {
			ui::codeViewToggle();
		}
		int line = player_.current() ? player_.current()->line : -1;
		bool python = code && ui::codeView() == ui::CodeView::Python;
		if (python ? ui::pythonCode(*code, line, &breakpoints_)
		           : ui::pseudocode(pseudocode(), line, &breakpoints_)) {
			player_.setBreakpoints(breakpoints_);
		}
		int count = static_cast<int>(std::ranges::count(breakpoints_, true));
		if (count == 0) {
			ui::hint(python ? "Click a line to pause at its pseudocode line."
			                : "Click a line to pause there while playing.");
		} else {
			ui::hint("%d breakpoint%s: playing pauses there.", count, count == 1 ? "" : "s");
			ImGui::SameLine();
			if (ImGui::SmallButton("Clear")) {
				breakpoints_.assign(breakpoints_.size(), false);
				player_.setBreakpoints(breakpoints_);
			}
		}
	}

	// Quiz mode: a checkbox, and while playback waits at a question, the question with its choices
	void quizSection() {
		// A new question must be seen: the card opens and the panel scrolls to it, while it unfolds
		bool waiting = quiz_ && player_.waitingAtGate();
		if (waiting && quizShownAt_ != player_.cursor()) {
			quizShownAt_ = player_.cursor();
			quizShowUntil_ = ImGui::GetTime() + 2.0 * theme::tokens::MOTION_BASE / 1000.0;
			ui::openSection("quiz");
		} else if (!waiting) {
			quizShownAt_ = static_cast<std::size_t>(-1);
		}
		float top = ImGui::GetCursorScreenPos().y;
		if (ui::beginSection("Quiz")) {
			quizContent();
			ui::endSection();
		}
		if (waiting && ImGui::GetTime() < quizShowUntil_) {
			float viewTop = ImGui::GetWindowPos().y;
			float below = ImGui::GetCursorScreenPos().y - (viewTop + ImGui::GetWindowHeight());
			float above = viewTop - top;
			if (below > 0.f || above > 0.f) {
				ImGui::SetScrollY(ImGui::GetScrollY() + (below > 0.f ? below : -above));
			}
		}
	}
	void quizContent() {
		if (ui::checkbox("Ask me what happens next", &quiz_)) {
			applyQuizGate();
			quizRight_ = 0;
			quizAsked_ = 0;
		}
		if (!quiz_) {
			return;
		}
		ImGui::SameLine();
		ui::hint("%d / %d right", quizRight_, quizAsked_);
		if (!player_.waitingAtGate()) {
			ui::hint("Play or step: playback stops before each question.");
			return;
		}
		prepareQuestion();
		if (question_.options.size() < 2) {
			// Nothing to choose from (a run with one such step): let it pass
			player_.openGate();
			return;
		}
		ui::note("What happens next?", ui::ACCENT);
		for (int i = 0; i < static_cast<int>(question_.options.size()); i++) {
			bool wrong = question_.wrong[static_cast<size_t>(i)];
			if (wrong) {
				ImGui::PushStyleColor(ImGuiCol_Button, ui::DANGER);
			}
			std::string label =
			    std::format("{}  {}##quiz{}", i + 1, question_.options[static_cast<size_t>(i)], i);
			if (ImGui::Button(label.c_str(), {-1.f, 0.f}) && !wrong) {
				answer(i);
			}
			if (wrong) {
				ImGui::PopStyleColor();
			}
		}
		if (std::ranges::count(question_.wrong, true) > 0) {
			ImGui::TextColored(ui::WARNING, "Not quite: try again.");
			ImGui::SameLine();
			if (ImGui::SmallButton("Show me")) {
				answer(question_.correct, false);
			}
		}
	}

	// The saved speed and the smooth motion setting
	void saveSpeed(Settings& settings) const {
		settings.setDouble(prefix_ + ".speed", player_.speed());
		settings.setBool(prefix_ + ".smooth_motion", smoothMotion_);
		settings.set("app.code_view", ui::codeViewId(ui::codeView()));
	}
	void loadSpeed(const Settings& settings) {
		player_.setSpeed(settings.getDouble(prefix_ + ".speed", player_.speed(), Player<State>::MIN_SPEED,
		                                    Player<State>::MAX_SPEED));
		smoothMotion_ = settings.getBool(prefix_ + ".smooth_motion", smoothMotion_);
		ui::CodeView view{};
		if (ui::codeViewFromId(settings.getString("app.code_view", "pseudocode"), view)) {
			ui::setCodeView(view);
		}
	}

	Player<State> player_;
	// How far the animation of the step shown is (see syncMotion() and animatedEvent())
	StepClock motion_;
	bool smoothMotion_ = true;
	// The call stack row under the mouse (index into the state's frames), -1 = none; the drawing can
	// highlight what that call works on
	int hoveredFrame_ = -1;

private:
	// Breakpoints from "5" or "5,9" (1-based line numbers). Returns false (nothing changed) for a line the
	// pseudocode does not have.
	bool setBreakpointLines(std::string_view value) {
		std::vector<bool> lines(pseudocode().size(), false);
		for (const char *at = value.data(), *end = at + value.size();; at++) {
			std::size_t line = 0;
			auto [next, error] = std::from_chars(at, end, line);
			if (error != std::errc{} || line < 1 || line > lines.size() || (next != end && *next != ',')) {
				return false;
			}
			lines[line - 1] = true;
			at = next;
			if (at == end) {
				break;
			}
		}
		breakpoints_ = std::move(lines);
		breakpointsFor_ = &pseudocode();
		player_.setBreakpoints(breakpoints_);
		return true;
	}

	static std::string plainText(const Caption& caption) {
		std::string text;
		for (const CaptionPart& part : caption) {
			text += part.text;
		}
		return text;
	}

	void applyQuizGate() {
		if (quiz_) {
			player_.setGate([this](const Event& event) { return !describe(event).empty(); });
		} else {
			player_.setGate(nullptr);
		}
		question_ = {};
		resumeAfterQuiz_ = false;
		player_.holdAtGate();
	}

	// The question for the held-back event: its description and up to three others from nearby steps
	// of the same run (same kind of event first), shuffled
	void prepareQuestion() {
		std::size_t cursor = player_.cursor();
		if (question_.cursor == cursor) {
			return;
		}
		player_.prefetch(400);
		const std::vector<Event>& history = player_.history();
		const Event& next = history[cursor];
		std::string right = describe(next);
		std::vector<std::string> same;
		std::vector<std::string> other;
		std::size_t from = cursor > 400 ? cursor - 400 : 0;
		std::size_t to = std::min(history.size(), cursor + 400);
		for (std::size_t k = from; k < to; k++) {
			std::string text = k == cursor ? std::string{} : describe(history[k]);
			if (text.empty() || text == right) {
				continue;
			}
			auto& list = history[k].type == next.type ? same : other;
			if (std::ranges::find(list, text) == list.end()) {
				list.push_back(text);
			}
		}
		Rng rng(cursor * 2654435761ULL + 17);
		rng.shuffle(std::span(same));
		rng.shuffle(std::span(other));
		std::vector<std::string> options{right};
		for (auto* list : {&same, &other}) {
			for (const std::string& text : *list) {
				if (options.size() < 4) {
					options.push_back(text);
				}
			}
		}
		rng.shuffle(std::span(options));
		question_.cursor = cursor;
		question_.correct = static_cast<int>(std::ranges::find(options, right) - options.begin());
		question_.options = std::move(options);
		question_.wrong.assign(question_.options.size(), false);
	}

	// counts = false for "Show me": the step is applied without a point
	void answer(int choice, bool counts = true) {
		prepareQuestion();
		if (choice < 0 || choice >= static_cast<int>(question_.options.size())) {
			return;
		}
		bool firstTry = std::ranges::count(question_.wrong, true) == 0;
		if (choice != question_.correct) {
			question_.wrong[static_cast<size_t>(choice)] = true;
			if (firstTry) {
				quizAsked_++;
			}
			return;
		}
		if (counts && firstTry) {
			quizAsked_++;
			quizRight_++;
		}
		player_.openGate();
		player_.stepForward();
		question_ = {};
		if (resumeAfterQuiz_ && !player_.atEnd()) {
			player_.play();
		}
		resumeAfterQuiz_ = false;
	}

	struct Question {
		std::size_t cursor = static_cast<std::size_t>(-1); // the step it was made for
		std::vector<std::string> options;
		int correct = 0;
		std::vector<bool> wrong; // choices already tried
	};
	bool quiz_ = false;
	Question question_;
	std::size_t quizShownAt_ = static_cast<std::size_t>(-1); // the step whose question was scrolled to
	double quizShowUntil_ = 0.0;
	bool resumeAfterQuiz_ = false;
	int quizRight_ = 0;
	int quizAsked_ = 0;

	playback::Timeline timeline_; // the marks on the step slider
	std::string prefix_;
	std::vector<bool> breakpoints_;                                 // by pseudocode line
	const std::vector<std::string_view>* breakpointsFor_ = nullptr; // the pseudocode they belong to
};
