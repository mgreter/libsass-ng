#!/usr/bin/env python3
"""Exercise clean/build goal ordering using the production Makefile."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class CleanGoalsTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="libsass-make-clean-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        source = Path(__file__).resolve().parent.parent
        shutil.copyfile(source / "Makefile", self.root / "Makefile")
        for name in ("src", "include", "utils", "test", "sassc"):
            (self.root / name).mkdir()
        (self.root / "Makefile.conf").write_text(
            "SOURCES = sample.cpp\nCSOURCES =\nHPPFILES =\n", encoding="utf-8"
        )
        (self.root / "src" / "sample.cpp").write_text("int sample() { return 1; }\n", encoding="utf-8")
        (self.root / "utils" / "sass_spec.cpp").write_text(
            '#include <cstdio>\nint main(int argc, char** argv) { for (int i = 1; i < argc; ++i) std::puts(argv[i]); }\n',
            encoding="utf-8",
        )
        for name in ("hrx_filesystem.hpp", "progress.hpp"):
            (self.root / "utils" / name).touch()
        (self.root / "test" / "Makefile").write_text(
            ".PHONY: test\ntest: ../lib/libsass.a\n\t@echo NATIVE_MAKEFLAGS $(MAKEFLAGS)\n",
            encoding="utf-8",
        )
        (self.root / "sassc" / "Makefile").write_text(
            ".PHONY: clean\nclean:\n\t@echo SASSC_CLEAN\n", encoding="utf-8"
        )
        self.make = shutil.which("gmake") or shutil.which("make")
        if not self.make:
            self.fail("GNU make is required")

    def run_make(self, *goals):
        result = subprocess.run(
            [self.make, "-j32", "SASS_TEST_TIMEOUT=2", *goals],
            cwd=self.root, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, env=os.environ.copy(), timeout=120,
        )
        self.assertEqual(result.returncode, 0, result.stdout)
        return result.stdout

    def test_cleanup_before_test_rebuilds_archive(self):
        for clean in ("clean", "clean-objects", "clean-all"):
            with self.subTest(clean=clean):
                self.run_make("static")
                self.assertTrue((self.root / "lib" / "libsass.a").is_file())
                output = self.run_make(clean, "test")
                self.assertTrue((self.root / "lib" / "libsass.a").is_file())
                self.assertLess(output.index("rm -f lib/"), output.index("NATIVE_MAKEFLAGS"))
                self.assertIn("-j32", output[output.index("NATIVE_MAKEFLAGS"):])
                self.assertIn("--timeout\n2", output.replace("\r\n", "\n"))
                if clean == "clean-all":
                    self.assertLess(output.index("SASSC_CLEAN"), output.index("NATIVE_MAKEFLAGS"))

    def test_requested_order_is_respected(self):
        self.run_make("test", "clean")
        self.assertFalse((self.root / "lib" / "libsass.a").exists())

    def test_clean_failure_stops_test(self):
        result = subprocess.run(
            [self.make, "-j32", "RM=libsass_nonexistent_clean_command", "clean", "test"],
            cwd=self.root, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, timeout=120,
        )
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertNotIn("NATIVE_MAKEFLAGS", result.stdout)


if __name__ == "__main__":
    unittest.main()
