"""The catalogue: GitHub Releases read through a fake network, verified downloads, local imports."""

from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path

from pocket_hub.firmware import BadRelease
from pocket_hub.releases import Catalogue, FetchError, check_url

from .fakes_firmware import FakeTransport, fake_image, release_files, write_release


class UrlTests(unittest.TestCase):
    def test_only_https_on_github_hosts(self) -> None:
        check_url("https://api.github.com/repos/x/y/releases")
        check_url("https://github.com/x/y/releases/download/rc6/firmware.bin")
        check_url("https://objects.githubusercontent.com/abc")
        for url in (
            "http://api.github.com/repos/x/y/releases",
            "https://evil.example/firmware.bin",
            "https://github.com.evil.example/",
            "https://user@github.com/x",
            "https://github.com:8443/x",
            "file:///etc/passwd",
        ):
            with self.subTest(url=url), self.assertRaises(FetchError):
                check_url(url)


class CatalogueTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.data = Path(self.tmp.name)
        self.now = 1000.0
        self.net = FakeTransport({"rc6": release_files(tag="rc6")})
        self.cat = Catalogue(self.net, self.data, clock=lambda: self.now)

    def test_lists_with_the_manifest_checks(self) -> None:
        listed = self.cat.releases()
        self.assertEqual(listed["state"], "ok")
        (rc6,) = listed["releases"]
        self.assertEqual(
            (rc6["tag"], rc6["manifest"], rc6["compatible"], rc6["downloaded"]), ("rc6", "ok", True, False)
        )
        self.assertEqual(rc6["upgrade_from"], ["rc5"])
        self.assertEqual(rc6["page"], "https://github.com/sonixz/pocket-brain/releases/tag/rc6")

    def test_the_list_is_kept_five_minutes(self) -> None:
        self.cat.releases()
        asked = len(self.net.asked)
        self.now += 60
        self.cat.releases()
        self.assertEqual(len(self.net.asked), asked)
        self.now += 300
        self.cat.releases()
        self.assertGreater(len(self.net.asked), asked)

    def test_lists_only_reads_manifests_never_images(self) -> None:
        self.cat.releases()
        self.assertFalse([u for u in self.net.asked if u.endswith("firmware.bin")])

    def test_drafts_odd_tags_and_releases_without_manifest(self) -> None:
        extra = [
            {"tag_name": "rc7", "draft": True, "assets": []},
            {"tag_name": "../../x", "draft": False, "assets": []},
            {"tag_name": "rc1", "draft": False, "assets": [], "html_url": "https://evil.example/"},
        ]
        net = FakeTransport({"rc6": release_files(tag="rc6")}, extra)
        listed = Catalogue(net, self.data).releases()["releases"]
        self.assertEqual([r["tag"] for r in listed], ["rc6", "rc1"])
        self.assertEqual(listed[1]["manifest"], "missing")
        self.assertEqual(listed[1]["page"], "")

    def test_a_manifest_naming_another_tag_is_invalid(self) -> None:
        net = FakeTransport({"rc6": release_files(tag="rc5")})
        (entry,) = Catalogue(net, self.data).releases()["releases"]
        self.assertEqual((entry["manifest"], entry["problem"]), ("invalid", "tag_mismatch"))

    def test_network_trouble_is_a_state_not_a_crash(self) -> None:
        self.net.fail = FetchError("offline", "GitHub could not be reached from this computer.")
        listed = self.cat.releases()
        self.assertEqual((listed["state"], listed["error"], listed["releases"]), ("error", "offline", []))

    def test_off_when_there_is_no_network(self) -> None:
        self.assertEqual(Catalogue(None, self.data).releases()["state"], "off")
        with self.assertRaises(BadRelease) as ctx:
            Catalogue(None, self.data).download("rc6")
        self.assertEqual(ctx.exception.code, "offline_mode")

    def test_download_verifies_and_keeps(self) -> None:
        self.cat.releases()
        got = self.cat.download("rc6")
        self.assertTrue(got["compatible"])
        self.assertEqual(got["origin"], "github")
        kept = self.data / "firmware" / "rc6"
        self.assertEqual(
            sorted(p.name for p in kept.iterdir()),
            ["SHA256SUMS", "firmware.bin", "origin", "pocket-brain-firmware.json"],
        )
        self.assertEqual([r["tag"] for r in self.cat.local()], ["rc6"])
        self.assertTrue(self.cat.releases()["releases"][0]["downloaded"])

    def test_download_needs_a_listed_release(self) -> None:
        with self.assertRaises(BadRelease) as ctx:
            self.cat.download("rc6")
        self.assertEqual(ctx.exception.code, "not_listed")
        with self.assertRaises(BadRelease):
            self.cat.download("../rc6")

    def test_a_tampered_image_is_not_kept(self) -> None:
        files = release_files(tag="rc6")
        image = bytearray(files["firmware.bin"])
        image[100] ^= 0xFF
        files["firmware.bin"] = bytes(image)
        cat = Catalogue(FakeTransport({"rc6": files}), self.data)
        cat.releases()
        with self.assertRaises(BadRelease) as ctx:
            cat.download("rc6")
        self.assertEqual(ctx.exception.code, "digest_mismatch")
        self.assertEqual(sorted(p.name for p in (self.data / "firmware").iterdir()), [])

    def test_an_incompatible_release_is_not_kept(self) -> None:
        cat = Catalogue(FakeTransport({"rc6": release_files(fake_image(chip_id=5), tag="rc6")}), self.data)
        cat.releases()
        with self.assertRaises(BadRelease) as ctx:
            cat.download("rc6")
        self.assertEqual(ctx.exception.code, "not_compatible")
        self.assertEqual(cat.local(), [])

    def test_a_file_changed_on_disk_later_shows(self) -> None:
        self.cat.releases()
        self.cat.download("rc6")
        image = self.data / "firmware" / "rc6" / "firmware.bin"
        image.write_bytes(image.read_bytes()[:-1] + b"\0")
        (entry,) = self.cat.local()
        self.assertEqual((entry["problem"], entry["compatible"]), ("digest_mismatch", False))
        self.assertIsNone(
            self.cat.find_image(
                json.loads((self.data / "firmware" / "rc6" / "pocket-brain-firmware.json").read_text())[
                    "image"
                ]["sha256"]
            )
        )

    def test_import_a_local_build(self) -> None:
        folder = write_release(self.data / "build" / "rc6", release_files(tag="rc6"))
        got = Catalogue(None, self.data).import_folder(folder)
        self.assertEqual(got["origin"], "local")
        self.assertIsNotNone(Catalogue(None, self.data).find_image(got["image_sha256"]))


if __name__ == "__main__":
    unittest.main()
