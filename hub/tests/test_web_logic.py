"""Runs the page's own tests (``tests/web/*.test.mjs``) with Node's built-in test runner.

The page's reasoning lives in ``web/core.mjs`` and its words in ``web/strings.mjs``: plain
modules with no dependency, so Node can run them as they are. Without Node the test is
skipped on a developer's machine and fails in CI, where a skipped check would hide a break.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import unittest
from pathlib import Path

WEB_TESTS = Path(__file__).resolve().parent / "web"
NODE_MIN = 20


class WebLogicTests(unittest.TestCase):
    def missing(self, why: str) -> None:
        if os.environ.get("CI"):
            self.fail(f"{why} (required in CI)")
        self.skipTest(why)

    def test_page_logic_and_words(self) -> None:
        node = shutil.which("node")
        if node is None:
            self.missing(f"Node.js {NODE_MIN} or later is not installed: the page's logic tests did not run")
            return
        version = subprocess.run([node, "--version"], capture_output=True, text=True, timeout=30, check=False)
        major = int(version.stdout.strip().lstrip("v").split(".")[0] or 0)
        if major < NODE_MIN:
            self.missing(f"Node.js {version.stdout.strip()} is older than {NODE_MIN}")
            return
        files = sorted(str(path) for path in WEB_TESTS.glob("*.test.mjs"))
        self.assertEqual(len(files), 2, files)
        done = subprocess.run(
            [node, "--test", "--test-reporter=tap", *files],
            capture_output=True,
            text=True,
            timeout=180,
            check=False,
            cwd=WEB_TESTS,
        )
        report = done.stdout[-6000:] + done.stderr[-2000:]
        self.assertEqual(done.returncode, 0, report)
        self.assertRegex(done.stdout, r"# pass [1-9]\d*", report)
        self.assertIn("# fail 0", done.stdout, report)


if __name__ == "__main__":
    unittest.main()
