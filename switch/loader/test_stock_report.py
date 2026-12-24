import unittest

from stock_report import read_run, summarize


class StockReportTest(unittest.TestCase):
    def test_equal_frames_use_elapsed_time(self):
        rows, counts = read_run([
            "[frames] play=0 n=120 window=0",
            "[frames] play=1 n=120 window=1 mean_ms=20 gpu_ms=8 draws=800 enemies=10",
            "[frames] play=1 n=120 window=2 mean_ms=30 gpu_ms=10 draws=900 enemies=30",
            "[frames] play=1 n=10 window=3",
            "[stock] searches=15 batches=40",
            "[stock] searches=20 batches=60",
        ])
        self.assertEqual(list(rows), [1, 2])
        self.assertEqual(summarize(rows, list(rows)), (40, 25, 9, 850, 20))
        self.assertEqual(counts, {"searches": 35, "batches": 100})

    def test_invalid_runs(self):
        with self.assertRaises(ValueError):
            read_run(["[frames] n=120 play=0 window=0"])
        with self.assertRaises(ValueError):
            read_run(["[frames] n=120 play=1 window=1"] * 2)
