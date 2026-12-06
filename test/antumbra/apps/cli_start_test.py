import pathlib
import shutil
import subprocess
import sys
import tempfile


def main():
    executable = str(pathlib.Path(sys.argv[1]).resolve())
    fixtures = pathlib.Path(sys.argv[2])
    for name in (
        "progressive_faststart.mp4",
        "progressive_moov_end.mp4",
        "h264_aac.ts",
        "webm_vp8_vorbis.webm",
    ):
        fixture = str(fixtures / name)
        for options in ([], ["--start", "0.5"]):
            try:
                result = subprocess.run(
                    [executable, "--headless", *options, fixture],
                    capture_output=True,
                    text=True,
                    check=False,
                    timeout=30,
                )
            except subprocess.TimeoutExpired:
                raise SystemExit(f"{name} {options}: playback did not end") from None
            if result.returncode != 0:
                raise SystemExit(
                    f"{name} {options}: exit {result.returncode}\n{result.stderr}"
                )

    with tempfile.TemporaryDirectory(prefix="lux-cli-dash-path-") as directory:
        shutil.copyfile(
            fixtures / "progressive_faststart.mp4",
            pathlib.Path(directory) / "-fixture.mp4",
        )
        try:
            result = subprocess.run(
                [executable, "--headless", "--start", "0.5", "--", "-fixture.mp4"],
                cwd=directory,
                capture_output=True,
                text=True,
                check=False,
                timeout=30,
            )
        except subprocess.TimeoutExpired:
            raise SystemExit("dash-prefixed path: playback did not end") from None
        if result.returncode != 0:
            raise SystemExit(
                f"dash-prefixed path: exit {result.returncode}\n{result.stderr}"
            )


if __name__ == "__main__":
    main()
