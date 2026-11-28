#!/usr/bin/env python3
"""Generate the bundled CyUI-compatible subset with FontTools 4.61.0."""

import argparse
import hashlib
import json
from pathlib import Path
import re

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables._c_m_a_p import CmapSubtable


REVISION = 'a3de63245b4fa49c30e20d9838593a105affe774'
ALIASES = {
    'remove': 'subtract', 'undo': 'arrow_undo', 'redo': 'arrow_redo',
    'lock': 'lock_closed', 'starFill': 'star', 'paste': 'clipboard_paste',
    'connect': 'plug_connected', 'shuffle': 'arrow_shuffle',
    'openFile': 'folder_open', 'volume': 'speaker_2', 'mute': 'speaker_off',
    'trash': 'delete', 'close': 'dismiss', 'check': 'checkmark',
    'chevronDown': 'chevron_down', 'chevronUp': 'chevron_up',
    'chevronLeft': 'chevron_left', 'chevronRight': 'chevron_right',
    'more': 'more_horizontal', 'refresh': 'arrow_clockwise',
    'zoomIn': 'zoom_in', 'zoomOut': 'zoom_out', 'loop': 'arrow_repeat_all',
    'microphone': 'mic', 'headphone': 'headphones', 'audio': 'music_note_2',
    'note': 'music_note_1', 'equalizer': 'options',
    'view': 'eye', 'importFile': 'arrow_import', 'exportFile': 'arrow_export',
    'back': 'arrow_left', 'forward': 'arrow_right', 'sync': 'arrow_sync',
    'dockLeft': 'panel_left', 'newWindow': 'open', 'backToWindow': 'arrow_minimize',
    'dockRight': 'panel_right', 'dockBottom': 'panel_bottom', 'fullScreen': 'full_screen_maximize',
    'menu': 'navigation', 'touch': 'hand_draw', 'trim': 'cut',
    'download': 'arrow_download', 'presets': 'options',
    'contact': 'person', 'upload': 'arrow_upload', 'sort': 'arrow_sort',
    'viewAll': 'apps_list', 'hide': 'eye_off', 'error': 'error_circle',
    'help': 'question', 'brightness': 'brightness_high', 'colour': 'color',
    'repair': 'wrench', 'photo': 'image', 'tiles': 'apps',
    'list': 'text_bullet_list_ltr', 'statusCircle': 'circle',
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='Official font, JSON and LICENSE at the pinned revision')
    parser.add_argument('cyui_icons', type=Path, help='CyUI 1.3.0 include/cyui/Icons.h')
    args = parser.parse_args()
    destination = Path(__file__).resolve().parent
    original = args.source / 'FluentSystemIcons-Regular.ttf'
    mapping = json.loads((args.source / 'FluentSystemIcons-Regular.json').read_text())
    font = TTFont(original, recalcTimestamp=False)
    original_cmap = font.getBestCmap()
    cmap = {}
    records = {}
    for name, code in re.findall(r'const char\* (\w+) = .*?// U\+([A-F0-9]+)', args.cyui_icons.read_text()):
        fluent = ALIASES.get(name, name)
        candidates = [f'ic_fluent_{fluent}_{size}_regular' for size in [20, 24, 16, 28, 32, 48]]
        match = next((candidate for candidate in candidates if candidate in mapping), None)
        if match is None:
            raise ValueError(f'No Fluent equivalent for {name}: {fluent}')
        cmap[int(code, 16)] = original_cmap[mapping[match]]
        records[name] = {'cyui': code, 'fluent': match}
    table = CmapSubtable.newSubtable(4)
    table.platformID, table.platEncID, table.language = 3, 1, 0
    table.cmap = cmap
    font['cmap'].tables = [table]
    options = subset.Options()
    options.recalc_timestamp = False
    reducer = subset.Subsetter(options=options)
    reducer.populate(unicodes=cmap)
    reducer.subset(font)
    for name_id, value in [(1, 'CyVideoLab Symbols'), (2, 'Regular'), (4, 'CyVideoLab Symbols'), (6, 'CyVideoLabSymbols')]:
        font['name'].setName(value, name_id, 3, 1, 0x409)
    output = destination / 'CyVideoLabIcons.ttf'
    font.save(output)
    (destination / 'LICENSE').write_bytes((args.source / 'LICENSE').read_bytes())
    provenance = {'repository': 'https://github.com/microsoft/fluentui-system-icons', 'revision': REVISION,
                  'sourceSha256': hashlib.sha256(original.read_bytes()).hexdigest(),
                  'subsetSha256': hashlib.sha256(output.read_bytes()).hexdigest(), 'glyphs': records}
    (destination / 'mapping.json').write_text(json.dumps(provenance, indent=2) + '\n', encoding='utf-8', newline='\n')
    print(f'Generated {len(cmap)} glyphs, {output.stat().st_size} bytes.')


if __name__ == '__main__':
    main()
