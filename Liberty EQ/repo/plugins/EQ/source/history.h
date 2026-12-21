#pragma once
// Undo/redo history and the A/B slots. Plain C++, no plugin SDK, so it can be tested on its own.
// Each state is a set of parameter values plus the preset name that was showing at the time,
// so going back in history (or switching A/B) also brings back the right preset name.
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace liberty { namespace eq {

struct HistoryState
{
    std::vector<double> values;
    std::string name;
    bool operator== (const HistoryState& o) const { return values == o.values && name == o.name; }
};

class History
{
public:
    static constexpr size_t kMax = 100;   // how many steps back we keep

    // Start over with one state and nothing to undo.
    void reset (HistoryState s) { cur_ = std::move (s); undo_.clear(); redo_.clear(); }
    // Replace the current state without recording a step (A/B swap, project load).
    void rebase (HistoryState s) { cur_ = std::move (s); }
    // Record a finished change. Returns false when nothing changed.
    bool commit (HistoryState s)
    {
        if (s == cur_) return false;
        undo_.push_back (std::move (cur_));
        if (undo_.size() > kMax) undo_.erase (undo_.begin());
        cur_ = std::move (s);
        redo_.clear();
        return true;
    }

    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo()
    {
        if (undo_.empty()) return false;
        redo_.push_back (std::move (cur_));
        cur_ = std::move (undo_.back());
        undo_.pop_back();
        return true;
    }
    bool redo()
    {
        if (redo_.empty()) return false;
        undo_.push_back (std::move (cur_));
        cur_ = std::move (redo_.back());
        redo_.pop_back();
        return true;
    }

    // The slider view: states 0 .. size()-1, oldest first. position() is where we are now.
    int size() const { return (int) (undo_.size() + 1 + redo_.size()); }
    int position() const { return (int) undo_.size(); }
    // Jump to a state in one go. Returns false when we are already there.
    bool seek (int index)
    {
        index = std::max (0, std::min (size() - 1, index));
        if (index == position()) return false;
        while (position() > index) { redo_.push_back (std::move (cur_)); cur_ = std::move (undo_.back()); undo_.pop_back(); }
        while (position() < index) { undo_.push_back (std::move (cur_)); cur_ = std::move (redo_.back()); redo_.pop_back(); }
        return true;
    }
    const HistoryState& current() const { return cur_; }

private:
    HistoryState cur_;
    std::vector<HistoryState> undo_, redo_;
};

// Two sets of settings, A and B. Each remembers its own preset name.
class AbSlots
{
public:
    void reset (const HistoryState& s) { saved_[0] = saved_[1] = s; slot_ = 0; }
    int slot() const { return slot_; }
    // Store what is showing in the active slot, switch, and return what the other slot held.
    HistoryState swap (HistoryState showing)
    {
        saved_[slot_] = std::move (showing);
        slot_ = 1 - slot_;
        return saved_[slot_];
    }

private:
    HistoryState saved_[2];
    int slot_ = 0;
};

}} // namespace liberty::eq
