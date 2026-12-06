"""Renders the animated GIFs in the README (docs/sorting.gif, docs/grid.gif, docs/graph.gif).

Each frame is a screenshot of the app at one playback step (algoviz --screenshot ... --step N), with
both side panels hidden; Pillow puts them together. Needs a built app and Pillow:

    pip install pillow
    python docs/make_gifs.py build/bin/algoviz      (algoviz.exe on Windows)
"""

import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

DOCS = Path(__file__).resolve().parent
WIDTH = 720  # pixels; the screenshots are scaled down to this
FRAMES = 36
FRAME_MS = 140

# name: (arguments, last step to show)
RUNS = {
    "sorting": (["--mode", "0", "--algorithm", "merge"], 522),
    "grid": (["--mode", "1", "--preset", "1", "--algorithm", "astar"], 1380),
    "graph": (["--mode", "2", "--preset", "0", "--algorithm", "prim"], 39),
}


def screenshot(app: str, arguments: list[str], step: int, folder: Path) -> Image.Image:
    picture = folder / f"step{step}.png"
    command = [app, "--no-settings", "--hide", "both", "--screenshot", str(picture), "--step", str(step)]
    subprocess.run([*command, *arguments], check=True, timeout=60)
    with Image.open(picture) as image:
        height = round(image.height * WIDTH / image.width)
        return image.convert("RGB").resize((WIDTH, height), Image.LANCZOS)


def main() -> None:
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    app = str(Path(sys.argv[1]).resolve())
    for name, (arguments, last) in RUNS.items():
        with tempfile.TemporaryDirectory() as folder:
            steps = [round(last * i / (FRAMES - 1)) for i in range(FRAMES)]
            frames = [screenshot(app, arguments, step, Path(folder)) for step in steps]
        # One shared palette, from all frames, keeps the colours steady and the highlights bright
        sheet = Image.new("RGB", (WIDTH, frames[0].height * len(frames)))
        for i, frame in enumerate(frames):
            sheet.paste(frame, (0, i * frame.height))
        palette = sheet.quantize(colors=255, method=Image.Quantize.MAXCOVERAGE)
        frames = [frame.quantize(palette=palette, dither=Image.Dither.NONE) for frame in frames]
        durations = [FRAME_MS] * (FRAMES - 1) + [1600]  # rest on the result
        target = DOCS / f"{name}.gif"
        frames[0].save(target, save_all=True, append_images=frames[1:], duration=durations, loop=0,
                       optimize=True)
        print(f"{target.name}: {target.stat().st_size // 1024} KB")


if __name__ == "__main__":
    main()
