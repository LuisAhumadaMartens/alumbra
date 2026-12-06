import functools
import http.server
import pathlib
import ssl
import subprocess
import sys
import tempfile
import threading


MEDIA_FILES = (
    "progressive_faststart.mp4",
    "h264_aac.ts",
    "webm_vp8_vorbis.webm",
    "cli_h264_aac.mkv",
)


class RangeHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, format, *args):
        return

    def handle(self):
        try:
            super().handle()
        except (ConnectionResetError, ssl.SSLError):
            pass

    def do_GET(self):
        self.server.requests += 1
        filename = pathlib.Path(self.path.lstrip("/"))
        if filename.name != self.path.lstrip("/"):
            self.send_error(404)
            return
        media = pathlib.Path(self.directory) / filename
        if not media.is_file():
            self.send_error(404)
            return
        content = media.read_bytes()
        requested = self.headers.get("Range")
        start = 0
        end = len(content) - 1
        if requested is not None:
            unit, value = requested.split("=", 1)
            if unit != "bytes":
                self.send_error(416)
                return
            bounds = value.split("-", 1)
            start = int(bounds[0])
            if bounds[1]:
                end = min(int(bounds[1]), end)
            if start > end or start >= len(content):
                self.send_error(416)
                return
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {start}-{end}/{len(content)}")
        else:
            self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(end - start + 1))
        self.end_headers()
        self.wfile.write(content[start : end + 1])


def play(executable, urls, options=()):
    for url in urls:
        result = subprocess.run(
            [executable, "--headless", *options, url],
            capture_output=True,
            check=False,
            timeout=60,
        )
        if result.returncode != 0:
            sys.stderr.write(f"Playback failed for {url}\n")
            sys.stderr.write(result.stderr.decode(errors="replace"))
            return result.returncode
    return 0


def reject(executable, url, options):
    result = subprocess.run(
        [executable, "--headless", *options, url],
        capture_output=True,
        check=False,
        timeout=60,
    )
    if result.returncode != 14 or b"LUX-1009" not in result.stderr:
        sys.stderr.write(
            f"Expected source read failure for {url}, got {result.returncode}\n"
        )
        sys.stderr.write(result.stderr.decode(errors="replace"))
        return False
    return True


def https_test(executable, fixtures):
    with tempfile.TemporaryDirectory(prefix="cli-https-", dir=".") as directory:
        root = pathlib.Path(directory).resolve()
        config = root / "openssl.cnf"
        certificate = root / "cert.pem"
        key = root / "key.pem"
        config.write_text(
            "[req]\n"
            "distinguished_name = dn\n"
            "x509_extensions = extensions\n"
            "prompt = no\n"
            "[dn]\n"
            "CN = localhost\n"
            "[extensions]\n"
            "subjectAltName = DNS:localhost\n"
            "basicConstraints = critical,CA:TRUE\n"
            "keyUsage = critical,digitalSignature,keyCertSign\n"
        )
        subprocess.run(
            [
                "openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes",
                "-days", "1", "-keyout", str(key), "-out", str(certificate),
                "-config", str(config),
            ],
            check=True,
            capture_output=True,
        )
        handler = functools.partial(RangeHandler, directory=str(fixtures))
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        server.requests = 0
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(certificate, key)
        server.socket = context.wrap_socket(server.socket, server_side=True)
        server_thread = threading.Thread(target=server.serve_forever)
        server_thread.start()
        try:
            port = server.server_address[1]
            local = f"https://localhost:{port}/{MEDIA_FILES[0]}"
            wrong_host = f"https://127.0.0.1:{port}/{MEDIA_FILES[0]}"
            if not reject(executable, local, ()):
                return 1
            if not reject(executable, wrong_host, ("--ca-bundle", str(certificate))):
                return 1
            if not reject(executable, local, ("--ca-bundle", str(root / "missing.pem"))):
                return 1
            if server.requests != 0:
                sys.stderr.write("Rejected TLS connections reached the HTTP server\n")
                return 1
            urls = (f"https://localhost:{port}/{name}" for name in MEDIA_FILES)
            return play(executable, urls, ("--ca-bundle", str(certificate)))
        finally:
            server.shutdown()
            server.server_close()
            server_thread.join()


def main():
    executable = sys.argv[1]
    fixtures = pathlib.Path(sys.argv[2])
    mode = sys.argv[3] if len(sys.argv) > 3 else "http"
    if mode == "file":
        urls = ((fixtures / name).resolve().as_uri() for name in MEDIA_FILES)
        return play(executable, urls)
    if mode == "https":
        return https_test(executable, fixtures)
    if mode != "http":
        raise SystemExit(f"Unknown test mode: {mode}")
    handler = functools.partial(RangeHandler, directory=str(fixtures))
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    server.requests = 0
    server_thread = threading.Thread(target=server.serve_forever)
    server_thread.start()
    try:
        address, port = server.server_address
        urls = (f"http://{address}:{port}/{name}" for name in MEDIA_FILES)
        return play(executable, urls)
    finally:
        server.shutdown()
        server.server_close()
        server_thread.join()


if __name__ == "__main__":
    sys.exit(main())
