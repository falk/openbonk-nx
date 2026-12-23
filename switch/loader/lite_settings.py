"""Write a new copy of OpenBonk's game settings with the tested Lite video options."""

import argparse
import json
from pathlib import Path

VIDEO = {
    "low_performance_mode": 0,
    "grass_quality": 0,
    "shadow_quality": 0,
    "soft_particles": 0,
    "bloom": 0,
    "ambient_occlusion": 0,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument(
        "--hide-damage-numbers", action="store_true",
        help="Skip floating damage text for the Lite combat preset",
    )
    args = parser.parse_args()
    settings = json.loads(args.original.read_text(encoding="utf-8-sig"))
    video = settings.get("cfVideoSettings")
    if not isinstance(video, dict) or not VIDEO.keys() <= video.keys():
        parser.error("Expected an OpenBonk 0.1.45 game config.json")
    if args.hide_damage_numbers:
        visuals = settings.get("cfVisualsSettings")
        if not isinstance(visuals, dict) or "damage_numbers" not in visuals:
            parser.error("Expected cfVisualsSettings.damage_numbers")
        visuals["damage_numbers"] = 0
    video.update(VIDEO)
    result = json.dumps(settings, ensure_ascii=False, indent=2, allow_nan=False)
    with args.output.open("x", encoding="utf-8") as file:
        file.write(result + "\n")


if __name__ == "__main__":
    main()
