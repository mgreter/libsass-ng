"""Regression tests for the standalone HRX utility (run from any directory)."""
import os
from pathlib import Path
import shutil
import subprocess
import unittest
import uuid

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "bin" / ("hrx-util.exe" if os.name == "nt" else "hrx-util")


class NormalizeTests(unittest.TestCase):
    def setUp(self):
        self.work = Path.cwd() / ("hrx-util-test-" + uuid.uuid4().hex)
        self.work.mkdir()
        self.archive = self.work / "input.hrx"

    def tearDown(self):
        shutil.rmtree(self.work)

    def run_util(self, *args):
        return subprocess.run([str(EXE), *map(str, args)], stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, check=False)

    def normalize(self, data, scope="specs", mode="--stdout"):
        self.archive.write_bytes(data)
        return self.run_util("normalize", mode, "--scope", scope, self.archive)

    def test_specs_order_dividers_and_exact_content(self):
        source = (b"<====> z/output.css\nlast\n\n"
                  b"<====> a/warning-libsass\nwarn\n\n"
                  b"<====> a/output-libsass.css\nimpl\n\n"
                  b"<====> a/input.scss\n$var: 1;\r\n<===> collision\n\n"
                  b"<====> a/options.yml\noptions\n\n"
                  b"<====> a/_other.scss\na\0b\n"
                  b"<====> a/output.css\noutput\n\n"
                  b"<====> a/error\nerror\n\n"
                  b"<====> z/input.scss\nno newline")
        expected = (b"<====> z/input.scss\nno newline\n"
                    b"<====> z/output.css\nlast\n\n"
                    b"<====>\n" + b"=" * 80 + b"\n"
                    b"<====> a/options.yml\noptions\n\n"
                    b"<====> a/input.scss\n$var: 1;\r\n<===> collision\n\n"
                    b"<====> a/_other.scss\na\0b\n"
                    b"<====> a/output.css\noutput\n\n"
                    b"<====> a/output-libsass.css\nimpl\n\n"
                    b"<====> a/warning-libsass\nwarn\n\n"
                    b"<====> a/error\nerror\n")
        result = self.normalize(source)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, expected)
        again = self.normalize(result.stdout)
        self.assertEqual(again.stdout, expected)
        self.assertEqual(again.returncode, 0, again.stderr)
        self.archive.write_bytes(expected)
        self.assertEqual(self.run_util("normalize", "--check", "--scope", "specs", self.archive).returncode, 0)
        self.assertEqual(self.normalize(source, mode="--check").returncode, 1)
        self.archive.write_bytes(expected)
        for path, content in [("a/_other.scss", b"a\0b"), ("z/input.scss", b"no newline"),
                              ("z/output.css", b"last\n")]:
            cat = self.run_util("cat", self.archive, path)
            self.assertEqual(cat.returncode, 0, cat.stderr)
            self.assertEqual(cat.stdout, content)

    def test_layout_preserves_order_directories_and_empty_contents(self):
        source = b"<=> dir/\n<=> dir/z\n\n\n<=> empty\n<=> last\nend"
        result = self.normalize(source, "layout")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, b"<===> dir/\n<===> dir/z\n\n\n<===> empty\n<===> last\nend")
        self.archive.write_bytes(result.stdout)
        self.assertEqual(self.run_util("list", self.archive).stdout, b"dir/\ndir/z\nempty\nlast\n")
        self.assertEqual(self.normalize(result.stdout, "layout", "--check").returncode, 0)
        self.assertNotEqual(self.normalize(source).returncode, 0)

    def test_refuses_lossy_or_invalid_input(self):
        for source in [b"<=> x\na\n<=> x\nb", b"<=>\nkeep me\n<=> x\na",
                       b"<=> x\n\xff", b"not an archive"]:
            with self.subTest(source=source):
                result = self.normalize(source)
                self.assertEqual(result.returncode, 1)
                self.assertEqual(result.stdout, b"")
                self.assertTrue(result.stderr)
        divider = b"<=> x\na\n<=>\n" + b"=" * 80 + b"\n<=> y\nb"
        self.assertEqual(self.normalize(divider, "layout").returncode, 1)
        self.assertEqual(self.normalize(divider, "specs").returncode, 0)

    def test_nested_and_invocation(self):
        source = (b"<=> case/output.css\no\n\n<=> case/deep/b\nb\n\n"
                  b"<=> case/input.scss\ni\n\n<=> case/_lib\nl\n\n"
                  b"<=> other/input.sass\nx")
        result = self.normalize(source)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout,
            b"<===> case/input.scss\ni\n\n<===> case/deep/b\nb\n\n"
            b"<===> case/_lib\nl\n\n<===> case/output.css\no\n\n"
            b"<===>\n" + b"=" * 80 + b"\n<===> other/input.sass\nx")
        self.assertEqual(self.run_util("normalize", self.archive).returncode, 2)
        self.assertEqual(self.run_util("normalize", "--stdout", "--scope", "bad", self.archive).returncode, 2)
        self.assertEqual(self.run_util("normalize", "--check", "--scope", "specs", self.work / "missing").returncode, 1)

    def test_stable_sibling_and_category_order(self):
        paths = ["z/parent/output-z.css", "z/parent/_z.scss", "z/parent/inner_z/file",
                 "z/parent/warning-z", "z/parent/inner_a/file", "z/parent/_a.scss",
                 "z/parent/output-a.css", "z/parent/input.scss", "z/parent/options.yml",
                 "z/parent/warning-a", "z/parent/warning", "z/parent/error-z",
                 "z/parent/error-a", "z/parent/error", "a/input.scss"]
        source = b"".join(b"<===> " + p.encode() + b"\n" + p.encode() + b"\n\n" for p in paths)
        result = self.normalize(source)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.archive.write_bytes(result.stdout)
        listed = self.run_util("list", self.archive)
        self.assertEqual(listed.returncode, 0, listed.stderr)
        self.assertEqual(listed.stdout.decode().splitlines(), [
            "z/parent/options.yml", "z/parent/input.scss", "z/parent/_z.scss",
            "z/parent/inner_z/file", "z/parent/inner_a/file", "z/parent/_a.scss",
            "z/parent/output-z.css", "z/parent/output-a.css", "z/parent/warning",
            "z/parent/warning-z", "z/parent/warning-a", "z/parent/error",
            "z/parent/error-z", "z/parent/error-a", "a/input.scss"])
        self.assertEqual(self.run_util("normalize", "--check", "--scope", "specs", self.archive).returncode, 0)

    def test_normal_directory_preserves_direct_file_positions(self):
        paths = ["z.txt", "b/one", "a/one", "a/two", "y.txt", "c/one"]
        source = b"".join(b"<===> " + p.encode() + b"\n" + p.encode() + b"\n\n" for p in paths)
        result = self.normalize(source)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.archive.write_bytes(result.stdout)
        self.assertEqual(self.run_util("list", self.archive).stdout.decode().splitlines(), paths)
        self.assertEqual(self.run_util("normalize", "--check", "--scope", "specs", self.archive).returncode, 0)

    def test_empty_files_match_serializer_separators(self):
        source = b"<=> a/input.scss\n<=> a/output.css\n<=> b/input.scss\nx"
        result = self.normalize(source)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, b"<===> a/input.scss\n\n<===> a/output.css\n\n"
                         b"<===>\n" + b"=" * 80 + b"\n<===> b/input.scss\nx")
        self.archive.write_bytes(result.stdout)
        for path in ("a/input.scss", "a/output.css"):
            self.assertEqual(self.run_util("cat", self.archive, path).stdout, b"")

    def test_comments_only_true_delimiters_are_discarded(self):
        marker = b"=" * 80
        bad = [b"<=>\n" + marker + b"\n<=> x\na",
               b"<=> x\na\n<=>\n" + marker,
               b"<=> x\na\n<=>\n" + marker + b"\n",
               b"<=> x\na\n<=>\n" + marker + b"\n<=>\n" + marker + b"\n<=> y\nb",
               b"<=> x\na\n<=>\n" + marker + b"\r\n<=> y\nb",
               b"<=> x\na\n<=>\n" + marker + b"\n\n<=> y\nb"]
        for data in bad:
            with self.subTest(data=data):
                result = self.normalize(data)
                self.assertEqual(result.returncode, 1)
                self.assertEqual(result.stdout, b"")
                self.assertIn(b"comments", result.stderr)
        data = b"<=> x\n<=>\n" + marker + b"\n<=> y\nb"
        self.assertEqual(self.normalize(data).returncode, 0)

    def test_boundaries_and_all_entry_bytes(self):
        for size in (1, 2, 3, 4, 17, 80):
            with self.subTest(size=size):
                boundary = b"<" + b"=" * (size + 5) + b">"
                contents = {"a/input.scss": b".a { x: foo\\",
                            "a/empty": b"",
                            "a/output.css": b"a\r\nb\r\n\n",
                            "b/input.scss": b"<" + b"=" * size + b"> collision\n\0last",
                            "b/output.css": b"end\n\n"}
                source = b"".join(boundary + b" " + p.encode() + b"\n" + c +
                                  (b"\n" if i + 1 < len(contents) else b"")
                                  for i, (p, c) in enumerate(contents.items()))
                for scope in ("layout", "specs"):
                    result = self.normalize(source, scope)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    expected_boundary = b"<" + b"=" * max(3, size + 1) + b">"
                    self.assertTrue(result.stdout.startswith(expected_boundary + b" "))
                    self.archive.write_bytes(result.stdout)
                    listing = self.run_util("list", self.archive)
                    self.assertEqual(listing.returncode, 0, listing.stderr)
                    self.assertEqual(set(listing.stdout.splitlines()), {p.encode() for p in contents})
                    for path, content in contents.items():
                        cat = self.run_util("cat", self.archive, path)
                        self.assertEqual(cat.returncode, 0, cat.stderr)
                        self.assertEqual(cat.stdout, content)
                    self.assertEqual(self.run_util("normalize", "--check", "--scope", scope, self.archive).returncode, 0)

    def test_eof_escape_bytes_are_not_rewritten(self):
        for ending in (b"", b"\n"):
            value = b".a { x: foo\\" + ending
            result = self.normalize(b"<=> input.scss\n" + value)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.archive.write_bytes(result.stdout)
            self.assertEqual(self.run_util("cat", self.archive, "input.scss").stdout, value)

    def test_crlf_header_rejected_and_duplicate_details(self):
        self.assertEqual(self.normalize(b"<=> x\r\ncontent\r\n").returncode, 1)
        source = b"<=> x\na\n<=> x\nb\n<=> x\nc"
        result = self.normalize(source)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, b"")
        self.assertEqual(result.stderr.count(b"duplicate HRX path 'x' at byte"), 2)
        self.archive.write_bytes(source)
        cat = self.run_util("cat", self.archive, "x")
        self.assertEqual(cat.returncode, 0)
        self.assertEqual(cat.stdout, b"c")
        self.assertIn(b"last entry wins", cat.stderr)


if __name__ == "__main__":
    unittest.main()
