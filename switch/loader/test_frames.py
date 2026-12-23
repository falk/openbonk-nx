"""Regression tests for the camera comparisons in frames.py."""

import unittest

from frames import by_view


def frame(draws):
    return (
        "[frames] 1280x720 play=1 n=120 mean_ms=20 p95_ms=22 max_ms=24 "
        f"over_budget=100 gpu_ms=10 fence_ms=0 acquire_ms=0 draws={draws}"
    )


class CameraReports(unittest.TestCase):
    def test_depth(self):
        lines = [
            frame(900),
            "[view] depth=0",
            frame(700),
            "[view] far=308.0",
            frame(600),
            "[view] depth=1",
            frame(710).replace("play=1", "play=0"),
            frame(800),
            frame(910),
        ]
        rows = list(by_view(lines, "depth"))
        self.assertEqual([x for x, _ in rows], ["0", "1"])
        self.assertIn("Mean draws 600.0", rows[0][1])
        self.assertIn("Mean draws 910.0", rows[1][1])

    def test_objects(self):
        lines = [
            "[view] objects=140",
            frame(900),
            frame(600),
            "[view] objects=0",
            frame(800),
            frame(1100),
        ]
        rows = list(by_view(lines, "objects"))
        self.assertEqual([x for x, _ in rows], ["140", "0"])
        self.assertIn("Mean draws 600.0", rows[0][1])
        self.assertIn("Mean draws 1100.0", rows[1][1])

    def test_far(self):
        lines = [
            "[view] far=800.0",
            frame(100),
            frame(900),
            "[view] depth=1",
            frame(800),
        ]
        rows = list(by_view(lines))
        self.assertEqual(len(rows), 1)
        self.assertIn("Mean draws 850.0", rows[0][1])


if __name__ == "__main__":
    unittest.main()
