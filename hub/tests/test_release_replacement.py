"""A rebuilt release under the same tag (Loop 023a): Loop 022a rebuilt rc6, so one tag names two images.

Importing the new folder replaces the old one on this computer, says which image went away, and a plan
made for the old image is refused when it starts. Nothing here starts a program, opens a port or
writes to a reader.

The last class imports two real release folders, the old then the new, when ``POCKET_HUB_OLD_RELEASE_DIR``
and ``POCKET_HUB_RELEASE_DIR`` both name one (the Loop 022 and Loop 022a RC6 folders CI built).
"""

from __future__ import annotations

import contextlib
import hashlib
import io
import os
import tempfile
import unittest
from pathlib import Path

from pocket_hub.cli import main
from pocket_hub.firmware import BadRelease
from pocket_hub.releases import Catalogue

from .fakes_firmware import fake_image, release_files, write_release
from .test_backup_flow import wait
from .test_rollback_flow import RollbackBase


class ReplacementTests(RollbackBase):
    def setUp(self) -> None:
        super().setUp()
        self.old = hashlib.sha256(self.image).hexdigest()
        self.rebuilt = fake_image(size=8192, version="fake-2")
        self.new = hashlib.sha256(self.rebuilt).hexdigest()

    def reimport(self) -> dict[str, object]:
        folder = write_release(self.data / "incoming" / "rc6-rebuilt", release_files(self.rebuilt))
        return self.catalogue.import_folder(folder)

    def test_another_build_of_the_same_tag_says_which_image_went_away(self) -> None:
        answer = self.reimport()
        self.assertEqual((answer["tag"], answer["image_sha256"]), ("rc6", self.new))
        self.assertEqual(answer["replaced"], {"image_sha256": self.old})
        kept = self.catalogue.local()
        self.assertEqual([(r["tag"], r["image_sha256"]) for r in kept], [("rc6", self.new)])
        self.assertIsNone(self.catalogue.find_image(self.old))

    def test_the_same_build_again_replaces_nothing(self) -> None:
        self.reimport()
        self.assertNotIn("replaced", self.reimport())

    def test_a_plan_made_for_the_old_image_is_refused_when_it_starts(self) -> None:
        name = self.backup()
        ready = self.flow.prepare_update("sim-x4pro-1", "rc6", name, "works")
        self.assertEqual(ready["plan"]["request"]["image_sha256"], self.old)
        self.reimport()
        job = wait(self.flow, self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual((job["state"], job["result"]["code"]), ("failed", "image_not_verified"), job)
        image = self.data / "firmware" / "rc6" / "firmware.bin"
        self.assertEqual(image.read_bytes(), self.rebuilt)

    def test_after_the_replacement_backup_install_and_rollback_use_the_new_image(self) -> None:
        self.reimport()
        name = self.backup()
        ready = self.flow.prepare_update("sim-x4pro-1", "rc6", name, "works")
        self.assertEqual(ready["plan"]["request"]["image_sha256"], self.new)
        done = wait(self.flow, self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual(done["result"]["code"], "flashed", done)
        self.assertEqual(self.rollback(name)["result"]["code"], "restored")

    def test_a_refused_folder_leaves_the_kept_one_as_it_was(self) -> None:
        bad = release_files(self.rebuilt)
        bad["firmware.bin"] = self.rebuilt[:-1] + b"\x00"
        folder = write_release(self.data / "incoming" / "rc6-bad", bad)
        with self.assertRaises(BadRelease):
            self.catalogue.import_folder(folder)
        self.assertEqual([r["image_sha256"] for r in self.catalogue.local()], [self.old])

    def test_the_command_line_names_both_images(self) -> None:
        folder = write_release(self.data / "incoming" / "rc6-rebuilt", release_files(self.rebuilt))
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = main(["import-release", "--data-dir", str(self.data), str(folder)])
        self.assertEqual(code, 0)
        self.assertIn(f"image SHA-256 {self.new}", out.getvalue())
        self.assertIn(f"replaces the rc6 image kept before, SHA-256 {self.old}", out.getvalue())


@unittest.skipUnless(
    os.environ.get("POCKET_HUB_OLD_RELEASE_DIR") and os.environ.get("POCKET_HUB_RELEASE_DIR"),
    "POCKET_HUB_OLD_RELEASE_DIR and POCKET_HUB_RELEASE_DIR do not both name a release folder",
)
class RealReplacementTests(unittest.TestCase):
    def test_the_rebuilt_rc6_replaces_the_first_one(self) -> None:
        old = Path(os.environ["POCKET_HUB_OLD_RELEASE_DIR"])
        new = Path(os.environ["POCKET_HUB_RELEASE_DIR"])
        with tempfile.TemporaryDirectory() as tmp:
            catalogue = Catalogue(None, Path(tmp))
            first = catalogue.import_folder(old)
            second = catalogue.import_folder(new)
            self.assertEqual(first["tag"], second["tag"])
            self.assertNotEqual(first["image_sha256"], second["image_sha256"])
            self.assertEqual(second["replaced"], {"image_sha256": first["image_sha256"]})
            self.assertEqual([r["image_sha256"] for r in catalogue.local()], [second["image_sha256"]])


if __name__ == "__main__":
    unittest.main()
