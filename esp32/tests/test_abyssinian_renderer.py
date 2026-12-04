"""아비시니안 고양이 렌더러의 상태·쓰다듬기·작업·테마 배경을 실제 C 코드로 확인한다."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("cc"), "C 컴파일러가 필요합니다")
class AbyssinianRenderer(unittest.TestCase):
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
    if (argc != 5) return 2;
    muse_mode_t mode = (muse_mode_t)atoi(argv[1]);
    float happy = (float)atoi(argv[2]);
    float working = (float)atoi(argv[3]);
    uint32_t bg = (uint32_t)strtoul(argv[4], NULL, 16);

    if (muse_pixel_accent(mode) == 0 || muse_pixel_working_accent() == 0) return 4;
    muse_pixel_set_background(bg);
    muse_pixel_set_size(MUSE_PX_W);

    for (int i = 0; i < 10; i++) {
        muse_pose_t p = {
            .mode = mode,
            .t = 12.0f + i * 0.04f,
            .mode_t = 0.4f + i * 0.04f,
            .level = 0.55f,
            .happy = happy,
            .working = working,
        };
        muse_pixel_render(&p);
    }
    uint16_t frame[MUSE_PX_W * MUSE_PX_H];
    muse_pixel_scale(frame, MUSE_PX_W, 0, MUSE_PX_W - 1, 0, MUSE_PX_H - 1);
    return fwrite(frame, sizeof(frame), 1, stdout) == 1 ? 0 : 3;
}
''')
        cls.exe = root / "render"
        subprocess.run(
            ["cc", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
             "-I", str(ROOT / "components/muse"), str(source),
             str(ROOT / "avatar/abyssinian/muse_pixel.c"), "-lm", "-o", str(cls.exe)],
            check=True, capture_output=True, text=True,
        )

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def frame(self, mode, happy=0, working=0, bg="000000"):
        return subprocess.check_output(
            [str(self.exe), str(mode), str(happy), str(working), bg]
        )

    def test_every_mode_renders_a_complete_visible_frame(self):
        for mode in range(7):
            with self.subTest(mode=mode):
                frame = self.frame(mode)
                self.assertEqual(len(frame), 64 * 64 * 2)
                self.assertGreater(sum(value != 0 for value in frame), 400)

    def test_happy_changes_idle_but_does_not_mask_error(self):
        self.assertNotEqual(self.frame(1, happy=0), self.frame(1, happy=1))
        self.assertEqual(self.frame(5, happy=0), self.frame(5, happy=1))

    def test_working_changes_thinking_pose(self):
        self.assertNotEqual(self.frame(3, working=0), self.frame(3, working=1))

    def test_background_theme_recolors_backdrop(self):
        dark = self.frame(1, bg="000000")
        light = self.frame(1, bg="f6f3ee")
        self.assertNotEqual(dark, light)
        # (0, 0) 모서리는 배경색을 따른다.
        self.assertEqual(dark[:2], b"\x00\x00")
        self.assertNotEqual(light[:2], b"\x00\x00")


if __name__ == "__main__":
    unittest.main()
