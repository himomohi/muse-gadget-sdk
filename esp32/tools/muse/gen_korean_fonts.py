#!/usr/bin/env python3
# Korean localization tooling for the Muse Gadget SDK fork.
# Licensed under the Apache License, Version 2.0.
"""12/16px Unifont 또는 --readable의 20/24px Noto 한글 폰트를 재생성한다."""
import argparse
import gzip
import hashlib
import json
import re
import subprocess
import tempfile
import urllib.request
from pathlib import Path

VERSION = "16.0.04"
SHA256 = "0e3981ab552231b5a2a870f2b61741903a4bf25c23ef5aeb05fdced1b3c7af4d"
ROOT = Path(__file__).resolve().parents[2] / "components/muse/fonts"
RANGES = ["0x1100-0x11FF", "0x3130-0x318F", "0xA960-0xA97F", "0xAC00-0xD7A3", "0xD7B0-0xD7FF"]
parser = argparse.ArgumentParser()
parser.add_argument('--readable', action='store_true', help='큰 화면용 Noto 한글 폰트 생성')
parser.add_argument('--font-file', type=Path)
options = parser.parse_args()
with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    font = tmp / f"unifont-{VERSION}.otf"
    if options.readable:
        font = tmp / 'NotoSansCJKkr-Medium.otf'
        data = options.font_file.read_bytes() if options.font_file else urllib.request.urlopen(
            'https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/OTF/Korean/NotoSansCJKkr-Medium.otf').read()
        expected = '15c12166634936c31307b91bd049d95b4ba30c248e8c389b5388f75ae8ba90d6'
    else:
        data = urllib.request.urlopen(f"https://unifoundry.com/pub/unifont/unifont-{VERSION}/font-builds/unifont-{VERSION}.otf").read()
        expected = SHA256
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError("폰트 원본 SHA-256 불일치")
    font.write_bytes(data)
    variants = [(24, 'muse_font_ko_24'), (20, 'muse_font_ko_ui_20')] if options.readable else [(16, "muse_font_ko_16"), (12, "muse_font_ko_ui_12")]
    catalog = json.loads((ROOT.parent / 'translations/ko.json').read_text())
    ui_symbols = ''.join(sorted(set(''.join(catalog.values()) + '몰로새싹몽돌아기어린이어른경험치누적걸음다음성장만보기센서확인중새입양')))
    for size, name in variants:
        out = tmp / (name + ".c")
        args = ["bunx", "lv_font_conv@1.5.3", "--font", str(font), "--size", str(size),
                "--bpp", '2' if options.readable else '1', "--format", "lvgl", "--lv-font-name", name]
        if not options.readable:
            args += ['--no-compress']
        if options.readable:
            args += ['-r', '0x20-0xFF,0x2000-0x206F,0x3000-0x303F']
        if name == 'muse_font_ko_ui_20':
            args += ['--symbols', ui_symbols]
        else:
            for r in RANGES: args += ["-r", r]
        subprocess.run(args + ["-o", str(out)], check=True)
        source = out.read_text().replace('#include "lvgl/lvgl.h"', '#include "lvgl.h"')
        if options.readable:
            source = re.sub(r'\.line_height = \d+', f'.line_height = {size + 6}', source)
            source = re.sub(r'\.base_line = \d+', f'.base_line = {size // 4}', source)
        source = source.replace(str(font), font.name).replace(str(out), out.name)
        (ROOT / (name + ".c.gz")).write_bytes(gzip.compress(source.encode(), compresslevel=9, mtime=0))
        print("wrote", ROOT / (name + ".c.gz"))
