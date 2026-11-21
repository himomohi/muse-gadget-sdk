"""보드 설정과 사용자 아바타의 실제 선택 우선순위를 확인한다."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("cmake"), "CMake가 필요합니다")
class HamsterAvatarSelection(unittest.TestCase):
    def select(self, hamster, custom, abyssinian=False):
        source = (ROOT / "components/muse/CMakeLists.txt").read_text()
        start = source.index('    file(GLOB custom_avatar CONFIGURE_DEPENDS')
        end = source.index('    if(CONFIG_MUSE_BOARD_WAVESHARE_S3_175C', start)
        block = source[start:end]
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            component = root / "components/muse"
            component.mkdir(parents=True)
            if custom:
                (component / "avatar").mkdir()
                (component / "avatar/muse_pixel.c").touch()
            (root / "CMakeLists.txt").write_text(
                'cmake_minimum_required(VERSION 3.24)\nproject(avatar_select NONE)\n'
                'set(COMPONENT_DIR "${CMAKE_SOURCE_DIR}/components/muse")\n'
                f'set(CONFIG_MUSE_AVATAR_HAMSTER {"ON" if hamster else "OFF"})\n'
                f'set(CONFIG_MUSE_AVATAR_ABYSSINIAN {"ON" if abyssinian else "OFF"})\n'
                + block + '\nfile(WRITE "${CMAKE_BINARY_DIR}/selected.txt" "${srcs}")\n'
            )
            subprocess.run(["cmake", "-S", str(root), "-B", str(root / "build")],
                           check=True, capture_output=True, text=True)
            return (root / "build/selected.txt").read_text()

    def test_hamster_selected_by_profile(self):
        self.assertEqual(self.select(True, False), "../../avatar/hamster/muse_pixel.c")

    def test_default_remains_available(self):
        self.assertEqual(self.select(False, False), "../../avatar/muse_pixel.c")

    def test_abyssinian_selected_by_profile(self):
        self.assertEqual(self.select(False, False, abyssinian=True), "../../avatar/abyssinian/muse_pixel.c")

    def test_custom_avatar_keeps_priority(self):
        self.assertEqual(self.select(True, True), "avatar/muse_pixel.c")
        self.assertEqual(self.select(False, True, abyssinian=True), "avatar/muse_pixel.c")
