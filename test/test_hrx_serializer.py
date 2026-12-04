"""Optional cross-check against the installed sass-spec TypeScript serializer.

Set SASS_SPEC_DIR to the sass-spec checkout, then run this script from a writable
working directory. The checkout is read only. Requires Node, ts-node and g++.
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import uuid

ROOT = Path(__file__).resolve().parent.parent
SPEC = Path(os.environ["SASS_SPEC_DIR"]).resolve() if os.environ.get("SASS_SPEC_DIR") else None
EXE = ROOT / "bin" / ("hrx-util.exe" if os.name == "nt" else "hrx-util")
JS = r"""
const fs = require('fs');
const root = process.argv[1];
process.env.TS_NODE_PROJECT = root + '/tsconfig.json';
process.env.TS_NODE_TRANSPILE_ONLY = '1';
require(root + '/node_modules/ts-node/register/transpile-only');
const VirtualDirectory = require(root + '/lib/spec-directory/virtual-directory.ts').default;
(async () => {
  const cases = JSON.parse(fs.readFileSync(0, 'utf8'));
  const results = [];
  for (const data of cases) {
    try {
      const dir = await VirtualDirectory.fromContents(Buffer.from(data, 'base64').toString('utf8'));
      results.push({data: Buffer.from(await dir.asArchive(), 'utf8').toString('base64')});
    } catch (e) { results.push({error: String(e)}); }
  }
  process.stdout.write(JSON.stringify(results));
})().catch(e => { console.error(e); process.exitCode = 1; });
"""


def run(args, **kwargs):
    return subprocess.run(list(map(str, args)), stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, check=False, **kwargs)


def main():
    import base64
    if SPEC is None:
        raise SystemExit("Set SASS_SPEC_DIR to the sass-spec checkout")
    work = Path.cwd() / ("hrx-serializer-test-" + uuid.uuid4().hex)
    work.mkdir()
    try:
        checker = work / ("roundtrip.exe" if os.name == "nt" else "roundtrip")
        command = [os.environ.get("CXX", "g++"), "-std=c++11", "-O2", "-I", ROOT / "include"]
        if os.name == "nt":
            command.append("-static")
        command += ["-o", checker, ROOT / "test" / "hrx_roundtrip_check.cpp", ROOT / "lib" / "libsass.a", "-pthread"]
        built = run(command)
        if built.returncode:
            raise RuntimeError(built.stderr.decode(errors="replace"))
        all_files = sorted(p for p in (SPEC / "spec").rglob("*.hrx") if p.stat().st_size <= 200000)
        count = min(300, len(all_files))
        if not count:
            raise RuntimeError("no HRX archives found")
        files = [all_files[i * len(all_files) // count] for i in range(count)]
        original, output = work / "original.hrx", work / "output.hrx"
        normalized = []
        rejected = []
        for path in files:
            source = path.read_bytes()
            original.write_bytes(source)
            for scope in ("layout", "specs"):
                result = run([EXE, "normalize", "--stdout", "--scope", scope, original])
                if result.returncode:
                    rejected.append((str(path.relative_to(SPEC)), scope, result.stderr.decode(errors="replace").strip()))
                    continue
                output.write_bytes(result.stdout)
                comparison = run([checker, original, output])
                if comparison.returncode:
                    raise AssertionError((path, scope, comparison.stderr))
                check = run([EXE, "normalize", "--check", "--scope", scope, output])
                if check.returncode:
                    raise AssertionError((path, scope, "not idempotent", check.stderr))
                if scope == "specs":
                    normalized.append((str(path.relative_to(SPEC)), source, result.stdout))
        unchanged = sum(source == result for _, source, result in normalized)
        print("spec scope unchanged:", unchanged, "of", len(normalized))
        whitespace = SPEC / "spec" / "css" / "media" / "whitespace.hrx"
        if whitespace.exists():
            source = whitespace.read_bytes()
            result = run([EXE, "normalize", "--stdout", "--scope", "specs", whitespace])
            if result.returncode or result.stdout != source:
                raise AssertionError("css/media/whitespace.hrx should remain byte-identical")
            print("css/media/whitespace.hrx: unchanged")
        # The TypeScript serializer assumes a fixed <===> boundary, unlike the
        # native serializer. Also cover empty entries, EOF and CRLF contents.
        synthetic = [
            ("CRLF and empty", b"<========> a/input.scss\n.a { x: foo\\\r\n\n<========> a/output.css\n\n<========> b/input.scss\nlast"),
            ("boundary collision", b"<========> a/input.scss\n<===> collision\n\n<========> b/input.scss\nend"),
        ]
        for size in (1, 2, 4, 17, 80):
            boundary = b"<" + b"=" * (size + 5) + b">"
            candidate = b"<" + b"=" * size + b">"
            synthetic.append(("boundary " + str(size),
                              boundary + b" a/input.scss\n" + candidate + b" text\r\n\n" +
                              boundary + b" a/output.css\n\n" +
                              boundary + b" b/input.scss\nlast"))
        for name, source in synthetic:
            original.write_bytes(source)
            result = run([EXE, "normalize", "--stdout", "--scope", "specs", original])
            if result.returncode:
                raise AssertionError((name, result.stderr))
            output.write_bytes(result.stdout)
            if run([checker, original, output]).returncode:
                raise AssertionError((name, "native roundtrip"))
            normalized.append((name, source, result.stdout))
        env = os.environ.copy()
        if run(["node", "--no-experimental-strip-types", "-e", "0"]).returncode == 0:
            env["NODE_OPTIONS"] = (env.get("NODE_OPTIONS", "") + " --no-experimental-strip-types").strip()
        node = run(["node", "-e", JS, SPEC], env=env,
                   input=json.dumps([base64.b64encode(data).decode()
                                     for _, source, normalized_data in normalized
                                     for data in (source, normalized_data)]).encode())
        if node.returncode:
            raise RuntimeError(node.stderr.decode(errors="replace"))
        outputs = json.loads(node.stdout)
        if len(outputs) != 2 * len(normalized):
            raise AssertionError("TypeScript returned the wrong number of results")
        summaries = []
        for which in (0, 1):
            exact = 0
            differences = []
            ts_errors = []
            ts_roundtrip_failures = []
            for (name, source, data), item in zip(normalized, outputs[which::2]):
                if "error" in item:
                    ts_errors.append((name, item["error"]))
                    continue
                serialized = base64.b64decode(item["data"])
                if serialized == data:
                    exact += 1
                else:
                    differences.append(name)
                original.write_bytes(source if which == 0 else data)
                output.write_bytes(serialized)
                if run([checker, original, output]).returncode:
                    ts_roundtrip_failures.append(name)
            summaries.append((differences, ts_errors, ts_roundtrip_failures))
            print("TS serialization of", "original" if which == 0 else "normalized", ": exact", exact,
                  "different", len(differences), "TS errors", len(ts_errors),
                  "TS byte-roundtrip failures", len(ts_roundtrip_failures))
            print("difference examples:", differences[:5])
            print("TS error examples:", ts_errors[:3])
            print("TS byte-roundtrip failure examples:", ts_roundtrip_failures[:5])
        # The fixed TypeScript delimiter is expected to collide; the native
        # serializer must not. The ordinary synthetic case must match exactly.
        for differences, ts_errors, failures in summaries:
            if any(name == "CRLF and empty" for name in differences + failures) or any(name == "CRLF and empty" for name, _ in ts_errors):
                raise AssertionError("TypeScript CRLF/empty case differs")
            if "boundary collision" not in failures:
                raise AssertionError("TypeScript boundary collision not detected")
            for size in (1, 2, 4, 17, 80):
                name = "boundary " + str(size)
                if name in failures or any(error_name == name for error_name, _ in ts_errors):
                    raise AssertionError((name, "TypeScript changed entry bytes"))
                if (name in differences) != (size >= 4):
                    raise AssertionError((name, "unexpected boundary comparison"))
        print("sample:", count, "archives; normalizations:", count * 2 - len(rejected),
              "; rejected:", len(rejected), "; synthetic cases:", len(synthetic))
        print("rejection examples:", rejected[:5])
    finally:
        shutil.rmtree(work)


if __name__ == "__main__":
    main()
