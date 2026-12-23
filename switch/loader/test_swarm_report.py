"""Regression tests for the near-cap fixed-step timing report."""

import unittest

from swarm_report import summarize, visibility


def sample(count, mode=0, wall=1, game=1, updates=5, ticks=50, peak=10):
    return (
        f"[step] mode={mode} enemies={count} wall={wall} game={game} "
        f"updates={updates} ticks={ticks} peak={peak}"
    )


class SwarmReports(unittest.TestCase):
    def test_visibility_skips_grant_and_partial_counts(self):
        def screen(level, count):
            return f"[screen] level={level} live=30 buffer=30 sampled=30 visible={count}"

        rows = ["[kit] complete=1", screen(10, 29), sample(30, 3, wall=10),
                screen(10, 2), screen(10, 8), screen(10, 12).replace("sampled=30", "sampled=16"),
                "[kit] maxed=1", screen(40, 30), sample(30, 3, wall=11), screen(40, 4)]
        low, high = visibility(rows)
        self.assertIn("visible median 5, p90 8, peak 8", low)
        self.assertIn("visible median 4, p90 4, peak 4", high)

    def test_skip_ramp_and_weight_by_time(self):
        rows = [sample(100), sample(300), sample(300),
                sample(298, wall=2, game=0.5, updates=10, ticks=25)]
        self.assertEqual(list(summarize(rows)), [
            "Normal: 3.00 s, 15 player loops, 200.00 ms/loop, "
            "5.00 ticks/loop (peak 10), 0.500 game s/wall s"
        ])

    def test_split_control_and_restore(self):
        rows = [sample(300), sample(300, mode=1, ticks=5, peak=1),
                sample(299, mode=2)]
        control, restored = summarize(rows)
        self.assertTrue(control.startswith("One tick:"))
        self.assertIn("1.00 ticks/loop", control)
        self.assertTrue(restored.startswith("Restored:"))

    def test_equipment_requires_readback_and_skips_grant(self):
        rows = [sample(300), "[kit] complete=0", sample(300, 3), sample(300, 3)]
        self.assertEqual(list(summarize(rows)), [])
        rows[1] = "[kit] complete=1"
        self.assertTrue(list(summarize(rows))[0].startswith("Equipped: 1.00 s"))

    def test_clear_and_menu(self):
        rows = ["[kit] complete=1", sample(290, 3), sample(130, 3),
                "[frames] 1280x720 play=0 n=120", sample(20, 3, wall=15)]
        report, = summarize(rows)
        self.assertTrue(report.startswith("Equipped all counts: 1.00 s"))

    def test_balanced_crowd_comparison(self):
        rows = []
        for i, native in enumerate((1, 0, 0, 1)):
            rows += [f"[phase] block={i} native={native} n=300", sample(300, wall=50),
                     sample(300, updates=5 + native)]
        self.assertEqual(list(summarize(rows)), [])
        rows.append("[phase] block=4 native=1 n=300")
        unity, native = summarize(rows)
        self.assertIn("Unity contacts: 2.00 s, 10 player loops", unity)
        self.assertIn("Native crowd: 2.00 s, 12 player loops", native)
        fresh, cached = summarize(["[comparison] walls", *rows])
        self.assertTrue(fresh.startswith("Fresh wall checks"))
        self.assertTrue(cached.startswith("Cached wall checks"))

    def test_corrupt_or_incomplete(self):
        rows = [sample(300), "[step] mode=1 enemies=300", sample(300)]
        self.assertEqual(list(summarize(rows)), [])
