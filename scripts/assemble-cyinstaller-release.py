#!/usr/bin/env python3
"""Assemble one GitHub-mode release containing both Windows and Linux assets."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ['windows', 'linux', 'engine', 'out']:
        parser.add_argument('--' + name, required=True, type=Path)
    parser.add_argument('--previous', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    version = re.search(r'project\(CyVideoLab VERSION (\d+\.\d+\.\d+)',
                        (root / 'CMakeLists.txt').read_text(encoding='utf-8')).group(1)
    output = args.out.resolve()
    output.mkdir(parents=True, exist_ok=True)
    for platform, directory in [('win-x64', args.windows), ('linux-x64', args.linux)]:
        directory = directory.resolve(strict=True)
        metadata = json.loads((directory / 'update.json').read_text(encoding='utf-8-sig'))
        if metadata['version'] != version or metadata['app_id'] != 'mrmybal.cyvideolab':
            parser.error(f'{directory}: application/version mismatch')
        if metadata.get('signing') != {'mode': 'github'}:
            parser.error(f'{directory}: expected explicit GitHub verification mode')
        assets = metadata['assets'][platform]
        required = ['engine', 'payload', 'portable', 'portable_payload', 'setup']
        if platform == 'linux-x64':
            required.append('deb')
        if not set(required).issubset(assets):
            parser.error(f'{directory}: incomplete {platform} asset set')
        for kind in required:
            asset = assets[kind]
            name = asset['file']
            if Path(name).name != name:
                parser.error(f'Invalid asset name: {name}')
            source = directory / name
            if source.stat().st_size != asset['size'] or digest(source) != asset['sha256']:
                parser.error(f'Asset integrity mismatch: {name}')
            target = output / name
            if target.exists():
                if digest(target) != asset['sha256']:
                    parser.error(f'Refusing to replace a different release asset: {target}')
            else:
                try:
                    os.link(source, target)
                except OSError:
                    shutil.copy2(source, target)
    manifest = json.loads((root / '.cyinstaller/cyinstaller.json.in').read_text(encoding='utf-8'))
    if manifest.get('signing') != {'mode': 'github'}:
        parser.error('This distribution requires explicit signing.mode: github.')
    if (manifest['app']['name'] != 'CyVideoLab' or
            manifest['install'].get('default_dir') != '{programs}/{app.name}' or
            manifest['install'].get('allow_custom_dir') is not True):
        parser.error('Keep the CyVideoLab product name, its user Programs parent and a selectable installation directory.')
    common = output / 'cyinstaller.json'
    common.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n', encoding='utf-8', newline='\n')
    engine = str(args.engine.resolve(strict=True))
    subprocess.run([engine, 'manifest', 'validate', str(common)], check=True)
    command = [engine, 'release-manifest', '--manifest', str(common), '--changelog',
               str(root / 'CHANGELOG.md'), '--version', version, '--assets', str(output)]
    if args.previous:
        command.extend(['--previous', str(args.previous.resolve(strict=True))])
    subprocess.run(command, check=True)
    combined = json.loads((output / 'update.json').read_text(encoding='utf-8'))
    if set(combined['assets']) != {'win-x64', 'linux-x64'}:
        parser.error('The combined update manifest must contain both platforms.')
    files = sorted(path for path in output.iterdir() if path.is_file() and path.name != 'SHA256SUMS.txt')
    (output / 'SHA256SUMS.txt').write_text(''.join(f'{digest(path)}  {path.name}\n' for path in files),
                                         encoding='utf-8', newline='\n')
    print(f'Prepared CyVideoLab {version}: {len(files)} files plus SHA256SUMS.txt in {output}')


if __name__ == '__main__':
    main()
