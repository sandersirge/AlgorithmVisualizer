#pragma once

#include "core/structure_state.hpp"
#include "core/structures.hpp"
#include "gui/caption.hpp"
#include "gui/player_mode.hpp"

#include <SFML/Graphics/Color.hpp>

#include <array>
#include <memory>
#include <string>
#include <vector>

// The data structures tab: a binary heap, search trees (plain, AVL, red-black), hash tables
// (chaining, linear probing) and union-find run a list of operations step by step. The list comes
// from a seed or is typed by the user.
class StructuresMode : public PlayerMode<StructureState> {
public:
	StructuresMode();

	const char* name() const override { return "Data structures"; }
	void controls() override;
	void info() override;
	void update(double seconds) override;
	void draw(sf::RenderTarget& target, sf::FloatRect area) override;
	bool keyPressed(const sf::Event::KeyPressed& key) override;
	bool selectAlgorithm(std::string_view id) override;
	// ops=TEXT: run typed operations; size=N, seed=N: the random list; plus progress and quiz
	bool setOption(std::string_view name, std::string_view value) override;
	void saveSettings(Settings& settings) const override;
	void loadSettings(const Settings& settings) override;
	std::optional<Scenario> scenario() const override;
	// The operations run as typed operations (the text box shows them)
	std::string loadScenario(const Scenario& scenario, std::vector<std::string>& notes) override;

	// The operations of the current run (for the tests)
	const std::vector<Operation>& operations() const { return ops_; }

private:
	const DataStructure& structure() const { return *structure_; }
	StructureKind kind() const { return structure_->kind; }
	// Makes the random list from size and seed (unless typed operations are used) and restarts
	void regenerate();
	void restartRun();
	// Runs typed operations; false (with a message, the old list kept) when nothing usable was typed
	bool applyTyped(const std::string& text);
	// Goes to the start of operation k of the list (the step after its StructOp event)
	void seekOperation(int k);
	// The index into ops_ of the operation shown now (-1 before the first)
	int currentOperation() const;

	std::string_view algorithmId() const override { return structure_->id; }
	std::string_view algorithmName() const override { return structure_->name; }
	std::string inputSummary() const override { return status_bar::operationsInput(ops_.size()); }
	const std::vector<std::string_view>& pseudocode() const override { return structure_->pseudocode; }
	std::string_view stepUnit() const override { return "operation"; }
	Caption captionFor(const Event* event) const override;
	std::string describe(const Event& event) const override;

	// Words for the items of the state shown
	std::string nodeKey(int node) const;
	std::string cellName(int array, int index) const;
	std::string cellValue(int array, long long value) const;

	// Drawing (structures_mode_draw.cpp). before = the state on the other side of the step being
	// animated (nullptr at rest), t = 0..1 through that animation.
	void drawTree(sf::FloatRect area, const StructureState* before, float t);
	void drawCells(sf::FloatRect area, int array, const char* title, float t);
	void drawChains(sf::FloatRect area, const StructureState* before, float t);
	void drawSlots(sf::FloatRect area);

	const DataStructure* structure_ = nullptr;
	int size_ = 12;
	int seed_ = 7;
	bool typed_ = false;
	std::array<char, 1024> typedText_{};
	std::string appliedText_; // the typed operations running now (the box may hold newer text)
	std::string typedMessage_;
	bool typedError_ = false;
	std::vector<Operation> ops_;
	// The run reads these, so they are replaced only after the player dropped its generator
	std::unique_ptr<std::vector<Operation>> runOps_;
	std::unique_ptr<StructureTracer> tracer_;
	sf::RenderTarget* target_ = nullptr; // set by draw() for the helpers
};
