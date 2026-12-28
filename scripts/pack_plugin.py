#!/usr/bin/env python3
"""Pack a plugin's folder into the file the screen installs from a USB drive, <id>-<version>.dsplugin.

    scripts/pack_plugin.py examples/plugins/starter
    scripts/pack_plugin.py my-plugin --output /media/usb
"""

import argparse
import json
import re
import sys
import tarfile
from pathlib import Path
from typing import cast

MAX_BYTES = 16 * 1024 * 1024
MAX_FILES = 500


def pack(folder: Path, output: Path) -> Path:
    """Write the package of the plugin in `folder` into `output`, returning its path."""
    manifest = json.loads((folder / 'manifest.json').read_text(encoding='utf-8'))
    if not isinstance(manifest, dict):
        raise ValueError('manifest.json must hold an object')
    fields = cast('dict[str, object]', manifest)
    name, version = fields.get('id', ''), fields.get('version', '')
    if not isinstance(name, str) or not isinstance(version, str):
        raise ValueError('the manifest\'s id and version must be text, e.g. "1.0"')
    if not re.fullmatch(r'[a-z0-9-]+', name):
        raise ValueError("the manifest's id must be lower-case letters, digits and '-'")
    if not re.fullmatch(r'[A-Za-z0-9._-]+', version):
        raise ValueError('the manifest needs a version, e.g. "1.0"')

    files = sorted(path for path in folder.rglob('*')
                   # Not a package written here before: it would be packed into the next
                   if path.is_file() and path.suffix != '.dsplugin' and not any(part.startswith('.') for part in path.relative_to(folder).parts))
    if len(files) > MAX_FILES or sum(path.stat().st_size for path in files) > MAX_BYTES:
        raise ValueError(f'too large: at most {MAX_FILES} files and {MAX_BYTES // 1024 // 1024} MiB')

    target = output / f'{name}-{version}.dsplugin'
    with tarfile.open(target, 'w:gz', format=tarfile.GNU_FORMAT) as archive:
        for path in files:
            # Through a link to the file it names: the screen refuses links
            archive.add(path.resolve(), path.relative_to(folder).as_posix())
    return target


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('folder', type=Path, help="the plugin's folder, holding manifest.json")
    parser.add_argument('--output', type=Path, default=Path('.'), help='the folder to write into (default: here)')
    args = parser.parse_args()
    try:
        print(pack(args.folder, args.output))
    except (OSError, ValueError) as error:
        print(f"can't pack {args.folder}: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
