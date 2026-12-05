#!/usr/bin/env python3
"""Construit un manifeste public ; ne lit ni ne copie de clé privée."""
import argparse
import datetime
import hashlib
import json
from pathlib import Path


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("image", type=Path)
    p.add_argument("--version", required=True)
    p.add_argument("--url", required=True)
    p.add_argument("--notes-url", required=True)
    p.add_argument("--title", required=True)
    p.add_argument("--highlights", type=Path, required=True,
                   help="Fichier UTF-8 : trois à six phrases, une par ligne")
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    import re
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", args.version):
        p.error("Version attendue : majeure.mineure.correctif")
    highlights = [s.strip() for s in args.highlights.read_text().splitlines() if s.strip()]
    if not 3 <= len(highlights) <= 6 or any(len(s) >= 300 for s in highlights):
        p.error("Il faut trois à six phrases courtes")
    if not 0 < len(args.title) < 200 or any(c in args.title for c in "\r\n"):
        p.error("Titre invalide")
    digest = hashlib.sha256()
    with args.image.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    result = dict(format=1, version=args.version,
                  date=datetime.datetime.now(datetime.timezone.utc).isoformat(),
                  title=args.title, highlights=highlights, notes_url=args.notes_url,
                  size=args.image.stat().st_size, url=args.url, sha256=digest.hexdigest())
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n")


if __name__ == "__main__":
    main()
