import contextlib
import io
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

import desktop_playback

sys.path.insert(0, str(pathlib.Path(__file__).parent.parent / "antumbra" / "apps"))
import cli_http_integration_test


class DesktopPlaybackTest(unittest.TestCase):
    def test_windowed_and_transport_are_mutually_exclusive(self):
        result = subprocess.run(
            [sys.executable, desktop_playback.__file__, "assets", "player",
             "--windowed", "--transport", "file"],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("not allowed with argument", result.stderr)

    def test_transport_timeout_is_reported(self):
        path = subprocess.CompletedProcess([], 0, stdout="/tmp/clip.mp4\n")
        with (
            mock.patch.object(sys, "argv",
                              ["desktop_playback", "assets", "player",
                               "--transport", "https"]),
            mock.patch.object(desktop_playback.subprocess, "run", return_value=path),
            mock.patch.object(cli_http_integration_test, "conformance_play",
                              side_effect=subprocess.TimeoutExpired("player", 60)),
            contextlib.redirect_stderr(io.StringIO()),
        ):
            self.assertEqual(desktop_playback.main(), 1)

    def test_https_timeout_cleans_up_temporary_directory(self):
        context = mock.Mock()
        context.wrap_socket.side_effect = lambda sock, **kwargs: sock
        previous = os.getcwd()
        with tempfile.TemporaryDirectory() as root:
            try:
                os.chdir(root)
                with (
                    mock.patch.object(cli_http_integration_test.ssl, "SSLContext",
                                      return_value=context),
                    mock.patch.object(cli_http_integration_test.subprocess, "run"),
                    mock.patch.object(cli_http_integration_test, "reject",
                                      side_effect=subprocess.TimeoutExpired("player", 60)),
                ):
                    with self.assertRaises(subprocess.TimeoutExpired):
                        cli_http_integration_test.https_test("player", root)
                self.assertEqual(list(pathlib.Path(root).iterdir()), [])
            finally:
                os.chdir(previous)


if __name__ == "__main__":
    unittest.main()
