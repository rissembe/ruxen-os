#!/usr/bin/env python3
"""Prépare un inventaire R2 pour la CLI cf, sans connexion ni transfert."""
import argparse
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bucket', required=True)
    args = parser.parse_args()
    root = Path(__file__).parent / 'www'
    objects = []
    for path in root.rglob('*'):
        if not path.is_file() or path.is_symlink() or path.name.endswith('.new'):
            continue
        key = path.relative_to(root).as_posix()
        index = key.startswith('channels/') or key in ('packages/index', 'packages/index.sig')
        objects.append(dict(local_path=str(path.resolve()), key=key, size=path.stat().st_size,
                            phase=2 if index else 1))
    objects.sort(key=lambda item: (item['phase'], item['key']))
    print(json.dumps(dict(cli='cf', bucket=args.bucket, network_executed=False,
                          objects=objects), ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
