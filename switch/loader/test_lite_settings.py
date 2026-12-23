import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from lite_settings import VIDEO, main


class LiteSettings(unittest.TestCase):
    def test_combat_preset_is_opt_in(self):
        with tempfile.TemporaryDirectory() as folder:
            original = Path(folder) / "config.json"
            settings = {
                "cfVideoSettings": dict.fromkeys(VIDEO, 1),
                "cfVisualsSettings": {"damage_numbers": 1, "damage_flash": 1},
                "other": "keep",
            }
            original.write_text(json.dumps(settings), encoding="utf-8-sig")
            for hide in (True, False):
                dest = original.with_name(f"lite-{hide}.json")
                with patch("sys.argv", ["lite_settings", str(original), str(dest)] +
                           (["--hide-damage-numbers"] if hide else [])):
                    main()
                result = json.loads(dest.read_text())
                self.assertEqual(result["cfVideoSettings"], VIDEO)
                self.assertEqual(result["cfVisualsSettings"],
                                 {"damage_numbers": int(not hide), "damage_flash": 1})
                self.assertEqual(result["other"], "keep")
            self.assertEqual(json.loads(original.read_text(encoding="utf-8-sig")), settings)
