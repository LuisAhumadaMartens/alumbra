import argparse
import os
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("assets")
    parser.add_argument("executable")
    parser.add_argument("--windowed", action="store_true")
    args = parser.parse_args()
    if args.windowed and os.environ.get("LUX_RUN_WINDOWED_CONFORMANCE") != "1":
        print("Set LUX_RUN_WINDOWED_CONFORMANCE=1 to run the windowed playback test")
        return 77
    path = subprocess.run(
        [sys.executable, args.assets, "path", "--ids", "frame-numbered-h264-mp4"],
        stdout=subprocess.PIPE,
        text=True,
        check=False,
    )
    if path.returncode:
        return path.returncode
    try:
        result = subprocess.run(
            [args.executable, *([] if args.windowed else ["--headless"]), path.stdout.strip()],
            check=False,
            timeout=30,
        )
    except subprocess.TimeoutExpired:
        print("Desktop conformance playback timed out after 30 seconds", file=sys.stderr)
        return 1
    return result.returncode


if __name__ == "__main__":
    sys.exit(main())
