import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

from scripts.ensure_gp4_directories import main


class Gp4DirectoryTests(unittest.TestCase):
    def test_adds_nested_directories_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as temporary:
            gp4 = Path(temporary) / "Project.gp4"
            gp4.write_text(
                '<psproject><files>'
                '<file targ_path="sce_sys/about/right.sprx" />'
                '<file targ_path="sce_module/libc.prx" />'
                '<file targ_path="assets/textures/road.bmp" />'
                '<file targ_path="eboot.bin" />'
                '</files><rootdir /></psproject>',
                encoding="utf-8",
            )

            main(str(gp4))
            first = gp4.read_bytes()
            main(str(gp4))
            self.assertEqual(gp4.read_bytes(), first)

            root = ET.parse(gp4).getroot().find("rootdir")
            paths = set()

            def collect(parent, prefix=""):
                for node in parent.findall("dir"):
                    path = f"{prefix}/{node.get('targ_name')}" if prefix else node.get("targ_name")
                    paths.add(path)
                    collect(node, path)

            collect(root)
            self.assertEqual(paths, {
                "sce_sys", "sce_sys/about", "sce_module", "assets", "assets/textures"
            })


if __name__ == "__main__":
    unittest.main()
