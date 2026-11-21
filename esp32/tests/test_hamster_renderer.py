"""햄스터 렌더러의 상태와 쓰다듬기 반응을 실제 C 코드로 확인한다."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("cc"), "C 컴파일러가 필요합니다")
class HamsterRenderer(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        root = Path(cls.tmp.name)
        source = root / "render.c"
        source.write_text(r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "muse_pixel.h"
int main(int argc, char **argv) {
    if (argc != 3) return 2;
    muse_pose_t p = { .mode = (muse_mode_t)atoi(argv[1]), .t = 12.0f,
                      .mode_t = 0.5f, .level = 0.5f, .happy = (float)atoi(argv[2]) };
    uint16_t frame[MUSE_PX_W * MUSE_PX_H];
    muse_pixel_set_size(MUSE_PX_W);
    muse_pixel_render(&p);
    muse_pixel_scale(frame, MUSE_PX_W, 0, MUSE_PX_W - 1, 0, MUSE_PX_H - 1);
    return fwrite(frame, sizeof(frame), 1, stdout) == 1 ? 0 : 3;
}
''')
        cls.exe = root / "render"
        subprocess.run(["cc", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "components/muse"), str(source),
                        str(ROOT / "avatar/hamster/muse_pixel.c"), "-lm", "-o", str(cls.exe)],
                       check=True, capture_output=True, text=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def frame(self, mode, happy):
        return subprocess.check_output([str(self.exe), str(mode), str(happy)])

    def test_every_mode_renders_a_complete_visible_frame(self):
        for mode in range(7):
            with self.subTest(mode=mode):
                frame = self.frame(mode, 0)
                self.assertEqual(len(frame), 64 * 64 * 2)
                self.assertGreater(sum(value != 0 for value in frame), 200)

    def test_happy_changes_idle_but_does_not_mask_error(self):
        self.assertNotEqual(self.frame(1, 0), self.frame(1, 1))
        self.assertEqual(self.frame(5, 0), self.frame(5, 1))
