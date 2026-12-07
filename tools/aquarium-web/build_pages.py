#!/usr/bin/env python3
"""Copy the aquarium into its own URL path in a static site."""

import argparse
from pathlib import Path
from shutil import copyfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site_root", type=Path, help="Pages publishing root")
    target = parser.parse_args().site_root / "fish"
    web = Path(__file__).resolve().parent

    target.mkdir(parents=True, exist_ok=True)
    for filename in ("app.js", "style.css"):
        copyfile(web / filename, target / filename)
    copyfile(web.parent / "aquarium-script-scene" / "full_scene.js", target / "full_scene.js")
    html = (web / "index.html").read_text(encoding="utf-8")
    (target / "index.html").write_text(
        html.replace('src="../aquarium-script-scene/full_scene.js"', 'src="./full_scene.js"'),
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
