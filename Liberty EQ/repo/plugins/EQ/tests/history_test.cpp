// Tests for the undo history and the A/B slots (no plugin SDK needed).
#include <cstdio>
#include "../source/history.h"

using liberty::eq::AbSlots;
using liberty::eq::History;
using liberty::eq::HistoryState;

static int fails = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) ++fails; }
static HistoryState S (double v, const char* n) { return { { v }, n }; }

int main()
{
    {
        History h;
        h.reset (S (0, "Init"));
        check (h.size() == 1 && h.position() == 0 && !h.canUndo() && !h.canRedo(), "fresh history has one step");
        check (!h.commit (S (0, "Init")), "an unchanged state is not recorded");
        h.commit (S (1, "Init")); h.commit (S (2, "Init")); h.commit (S (3, "Big Wub"));
        check (h.size() == 4 && h.position() == 3, "three changes make four steps");
        check (h.undo() && h.current().values[0] == 2 && h.current().name == "Init", "undo goes back and restores the preset name");
        check (h.redo() && h.current().name == "Big Wub", "redo brings the preset name back");
        check (h.seek (0) && h.current().values[0] == 0 && h.position() == 0, "slider jump to the oldest step");
        check (h.canRedo() && h.size() == 4, "jumping back keeps the later steps");
        check (h.seek (3) && h.current().values[0] == 3, "slider jump to the newest step");
        check (!h.seek (3), "seeking where we already are does nothing");
        check (h.seek (99) == false && h.position() == 3, "seek clamps past the end");
        h.seek (1);
        h.commit (S (9, "Init"));
        check (h.size() == 3 && !h.canRedo() && h.position() == 2, "a new change after going back drops the old future");
        check (h.seek (-5) && h.position() == 0, "seek clamps below zero");
    }
    {
        History h;
        h.reset (S (0, "Init"));
        for (int i = 1; i <= 250; ++i) h.commit (S (i, "x"));
        check ((size_t) h.size() == History::kMax + 1, "history keeps at most 100 steps back");
        check (h.position() == 100 && h.current().values[0] == 250, "newest step is still current after trimming");
        h.seek (0);
        check (h.current().values[0] == 150, "oldest kept step is 100 changes back");
    }
    {
        // The bug that was reported: A/B must keep a separate preset name per side.
        AbSlots ab;
        ab.reset (S (0, "Init"));
        HistoryState onB = ab.swap (S (0, "Init"));        // A -> B
        check (ab.slot() == 1 && onB.name == "Init", "first swap lands on B with the starting name");
        HistoryState backOnA = ab.swap (S (5, "Wub Sub Boost")); // pick a preset on B, then swap to A
        check (ab.slot() == 0 && backOnA.name == "Init" && backOnA.values[0] == 0, "swapping back to A shows A's own name, not B's preset");
        HistoryState onB2 = ab.swap (S (0, "Init"));
        check (onB2.name == "Wub Sub Boost" && onB2.values[0] == 5, "B still remembers its preset and settings");
    }
    std::printf ("%d failures\n", fails);
    return fails ? 1 : 0;
}
