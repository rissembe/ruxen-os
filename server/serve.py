#!/usr/bin/env python3
"""Serveur de développement Ruxen, jamais un serveur public de production."""
import argparse
import functools
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


class Handler(SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def list_directory(self, path):
        self.send_error(403, "Liste des fichiers désactivée")
        return None

    def translate_path(self, path):
        result = Path(super().translate_path(path))
        # Évite de servir par mégarde une clé privée liée depuis www.
        try:
            result.resolve().relative_to(Path(self.directory).resolve())
        except ValueError:
            return str(Path(self.directory) / ".acces-refuse")
        return str(result)

    def send_head(self):
        # SimpleHTTPRequestHandler ne gère pas Range : téléchargement repris
        # disponible via un vrai serveur statique ; cette implémentation le fournit.
        path = Path(self.translate_path(self.path))
        range_header = self.headers.get("Range")
        if not range_header or not path.is_file():
            return super().send_head()
        import re
        match = re.fullmatch(r"bytes=(\d+)-", range_header)
        size = path.stat().st_size
        if not match or int(match[1]) >= size:
            self.send_response(416)
            self.send_header("Content-Range", f"bytes */{size}")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return None
        offset = int(match[1])
        stream = path.open("rb")
        stream.seek(offset)
        self.send_response(206)
        self.send_header("Content-Type", self.guess_type(str(path)))
        self.send_header("Content-Range", f"bytes {offset}-{size - 1}/{size}")
        self.send_header("Content-Length", str(size - offset))
        self.send_header("Accept-Ranges", "bytes")
        self.end_headers()
        return stream


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--bind", default="127.0.0.1")
    args = parser.parse_args()
    root = Path(__file__).parent / "www"
    root.mkdir(exist_ok=True)
    server = ThreadingHTTPServer((args.bind, args.port), functools.partial(Handler, directory=str(root)))
    print(f"Serveur Ruxen : http://{args.bind}:{args.port} — {root}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
