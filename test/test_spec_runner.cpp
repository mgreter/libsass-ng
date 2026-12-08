#define SASS_SPEC_TESTING 1
#define main sass_spec_runner_entry
#include "../utils/sass_spec.cpp"
#undef main

static SassVfsStatus ADDCALL load_test_string(void* cookie, SassVfsBuffer* buffer)
{
  const std::string* value = static_cast<const std::string*>(cookie);
  buffer->bytes = static_cast<char*>(sass_alloc_memory(value->empty() ? 1 : value->size()));
  if (!buffer->bytes) return SASS_VFS_OUT_OF_MEMORY;
  std::memcpy(buffer->bytes, value->data(), value->size());
  buffer->length = value->size(); buffer->release = NULL; buffer->release_cookie = NULL;
  return SASS_VFS_OK;
}
static void escaped_css_mismatch_is_not_hidden()
{
  const std::string root = absolute_path(".");
  std::string input = "a {x: \"a\\\\b\"}\n";
  std::string expected = "a {\n  x: \"a//b\";\n}\n";
  SassVfs* vfs = sass_vfs_create();
  assert(vfs && sass_vfs_set_byte_limit(vfs, 0) == SASS_VFS_OK && sass_vfs_set_file_limit(vfs, 0) == SASS_VFS_OK);
  assert(sass_vfs_register(vfs, (root + "/negative/input.scss").c_str(), &input, load_test_string) == SASS_VFS_OK);
  assert(sass_vfs_register(vfs, (root + "/negative/output.css").c_str(), &expected, load_test_string) == SASS_VFS_OK);
  Archive archive; archive.hrx = NULL; archive.path = "negative"; archive.physical_dir = ".";
  Case test; test.archive = &archive; test.input = "input.scss";
  Result result = run_case(test, root, vfs);
  sass_vfs_delete(vfs);
  assert(result.kind == Result::FAIL);
  assert(result.detail.find("CSS mismatch") != std::string::npos);
  assert(result.detail.find("//b") != std::string::npos);
  assert(result.detail.find("\\\\\\\\b") != std::string::npos);
}

static void text_diff_formatting()
{
  assert(SassTextDiff::display_width(false, 120) == 80);
  assert(SassTextDiff::display_width(true, 0) == 80);
  assert(SassTextDiff::display_width(true, 1) == 1);
  assert(SassTextDiff::display_width(true, 40) == 39);
  assert(SassTextDiff::display_width(true, 250) == 160);
  const std::string diff = SassTextDiff::format("first\nold\n\nlast", "first\nnew\ninsert\n\nlast", 53);
  const std::string border = "+" + std::string(51, '-') + "+\n";
  const std::string exact = border + "|   | expected" + std::string(11, ' ') + " |   | actual" + std::string(13, ' ') + " |\n" + border +
    "| 1 | first" + std::string(14, ' ') + " | 1 | first" + std::string(14, ' ') + " |\n" +
    "| 2 - old" + std::string(16, ' ') + " | 2 + new" + std::string(16, ' ') + " |\n" +
    "|   | " + std::string(19, ' ') + " | 3 + insert" + std::string(13, ' ') + " |\n" +
    "| 3 | " + std::string(19, ' ') + " | 4 | " + std::string(19, ' ') + " |\n" +
    "| 4 | last" + std::string(15, ' ') + " | 5 | last" + std::string(15, ' ') + " |\n" + border;
  assert(diff == exact);
  std::istringstream rows(diff); std::string row; size_t count = 0;
  while (std::getline(rows, row)) { assert(row.size() == 53); assert(row[0] == '|' || row[0] == '+'); assert(row[52] == '|' || row[52] == '+'); ++count; }
  assert(count == 9);
  const std::string header = border + "|   | expected" + std::string(11, ' ') + " |   | actual" + std::string(13, ' ') + " |\n" + border;
  assert(SassTextDiff::format("", "added", 53) == header +
    "|   | " + std::string(19, ' ') + " | 1 + added" + std::string(14, ' ') + " |\n" + border);
  assert(SassTextDiff::format("removed", "", 53) == header +
    "| 1 - removed" + std::string(12, ' ') + " |   | " + std::string(19, ' ') + " |\n" + border);
  const std::string narrow = SassTextDiff::format("old", "new", 30);
  const std::string narrow_border = "+" + std::string(28, '-') + "+\n";
  const std::string narrow_header = narrow_border + "| E   | expected" + std::string(12, ' ') + " |\n" +
    "| A   | actual" + std::string(14, ' ') + " |\n" + narrow_border;
  assert(narrow == narrow_header + "| E 1 - old" + std::string(17, ' ') + " |\n" +
    "| A 1 + new" + std::string(17, ' ') + " |\n" + narrow_border);
  const std::string narrow_added = SassTextDiff::format("", "added", 30);
  assert(narrow_added == narrow_header + "| E   | " + std::string(20, ' ') + " |\n| A 1 + added" + std::string(15, ' ') + " |\n" + narrow_border);
  const std::string narrow_removed = SassTextDiff::format("removed", "", 30);
  assert(narrow_removed == narrow_header + "| E 1 - removed" + std::string(13, ' ') + " |\n| A   | " + std::string(20, ' ') + " |\n" + narrow_border);
  assert(SassTextDiff::format("same\nold", "same\nnew", 30) == narrow_header +
    "| E 1 | same" + std::string(16, ' ') + " |\n| A 1 | same" + std::string(16, ' ') + " |\n" +
    "| E 2 - old" + std::string(17, ' ') + " |\n| A 2 + new" + std::string(17, ' ') + " |\n" + narrow_border);
  SassTextDiff::Table two_digits(53, 2);
  SassTextDiff::Line nine = {0, 3, 9}, ten = {0, 3, 10};
  two_digits.row("old", &nine, "new", &ten, '!', 0);
  assert(two_digits.out == border + "|    | expected" + std::string(10, ' ') + " |    | actual" + std::string(12, ' ') + " |\n" + border +
    "|  9 - old" + std::string(15, ' ') + " | 10 + new" + std::string(15, ' ') + " |\n");
  std::istringstream narrow_rows(narrow);
  while (std::getline(narrow_rows, row)) assert(row.size() == 30);
  assert(SassTextDiff::format("x", "y", 1).find(std::string(24, '-')) != std::string::npos);
  for (size_t width = 26; width <= 160; ++width) {
    std::istringstream sizes(SassTextDiff::format("abcdef\n\nx", "abcdef\nwide\nx", width));
    const size_t expected_width = width >= 52 && width % 2 == 0 ? width - 1 : width;
    while (std::getline(sizes, row)) assert(row.size() == expected_width);
  }
  std::string bytes = "\xE2\x98\x83";
  bytes += static_cast<char>(0xff); bytes += '\0'; bytes += "\t\\ ";
  const std::string rendered = SassTextDiff::format(bytes, "other", 160);
  assert(rendered.find("\\u{2603}\\xFF\\x00\\t\\\\\\x20") != std::string::npos);
  const std::string long_line(1024 * 1024, 'x');
  const std::string truncated = SassTextDiff::format(long_line, long_line + "y");
  assert(truncated.size() < 2000 && truncated.find("~y") != std::string::npos);
  assert(SassTextDiff::format(long_line, "other").find("~") != std::string::npos);
  const std::string wide_prefix = "\xF0\x9F\x98\x80\xF0\x9F\x98\x80\xF0\x9F\x98\x80";
  assert(SassTextDiff::format(wide_prefix + "x", wide_prefix + "y", 53).find("~y") != std::string::npos);
  assert(SassTextDiff::format(std::string(20, '\\') + "x", std::string(20, '\\') + "y", 53).find("~y") != std::string::npos);
  assert(SassTextDiff::format("~", "x").find("\\x7E") != std::string::npos);
  std::string lines;
  for (size_t i = 0; i < 1000; ++i) lines += "x\n";
  assert(SassTextDiff::format(lines, "other").find("[diff truncated]") != std::string::npos);
  assert(normalized_text("a\r\n\r\nb\n\n") == "a\n\nb");
  assert(normalized_text("a\r\rb\r") == "a\r\rb\r");
}

static void text_diff_number_width()
{
  std::string prefix;
  for (size_t i = 0; i < 7; ++i) prefix += "same\n";
  std::string out = SassTextDiff::format(prefix + "old\nend", prefix + "new\nend", 53);
  assert(out.find("| 8 - old") != std::string::npos && out.find("| 9 | end") != std::string::npos);
  prefix += "same\n";
  out = SassTextDiff::format(prefix + "old\nend", prefix + "new\nend", 53);
  assert(out.find("|  9 - old") != std::string::npos && out.find("| 10 | end") != std::string::npos);
  out = SassTextDiff::format(prefix + "end", prefix + "insert\nend", 53);
  assert(out.find("|  9 + insert") != std::string::npos);
  assert(out.find("|  9 | end") != std::string::npos && out.find("| 10 | end") != std::string::npos);
  out = SassTextDiff::format(prefix + "insert\nend", prefix + "end", 53);
  assert(out.find("|  9 - insert") != std::string::npos && out.find(" |    | ") != std::string::npos);
  assert(out.find("| 10 | end") != std::string::npos && out.find("|  9 | end") != std::string::npos);
  for (size_t i = 8; i < 97; ++i) prefix += "same\n";
  out = SassTextDiff::format(prefix + "old\nend", prefix + "new\nend", 53);
  assert(out.find("| 98 - old") != std::string::npos && out.find("| 99 | end") != std::string::npos);
  prefix += "same\n";
  out = SassTextDiff::format(prefix + "old\nend", prefix + "new\nend", 53);
  assert(out.find("|  99 - old") != std::string::npos && out.find("| 100 | end") != std::string::npos);
  out = SassTextDiff::format(prefix + "old\nend", prefix + "new\nend", 30);
  assert(out.find("| E  99 - old") != std::string::npos && out.find("| A 100 | end") != std::string::npos);
  std::string many;
  for (size_t i = 0; i < 200; ++i) many += "line\n";
  out = SassTextDiff::format(many, "", 53);
  assert(out.find("|  1 - line") != std::string::npos && out.find("| 80 - line") != std::string::npos);
  assert(out.find("| 81 - line") == std::string::npos && out.find("[diff truncated]") != std::string::npos);
  out = SassTextDiff::format("", many, 53);
  assert(out.find("|  1 + line") != std::string::npos && out.find("| 80 + line") != std::string::npos);
  assert(out.find("| 81 + line") == std::string::npos && out.find("[diff truncated]") != std::string::npos);
  std::string large_prefix;
  for (size_t i = 0; i < 100000; ++i) large_prefix += "x\n";
  out = SassTextDiff::format(large_prefix + "old", large_prefix + "new", 53);
  assert(out.find("|  99999 | x") != std::string::npos && out.find("| 100001 - old") != std::string::npos);
  SassTextDiff::Line huge = {0, 1, static_cast<size_t>(100000000)};
  assert(SassTextDiff::digits(huge.number) == 9);
  assert(SassTextDiff::number(&huge, 9) == "100000000");
  const size_t max_number = static_cast<size_t>(-1);
  SassTextDiff::Line maximum = {0, 1, max_number};
  assert(SassTextDiff::number(&maximum, SassTextDiff::digits(max_number)) == std::to_string(max_number));
  SassTextDiff::Table table(26, SassTextDiff::digits(huge.number));
  table.row("x", &huge, "y", &huge, '!', 0);
  assert(table.width == 29 && table.out.find("| E 100000000 - x") != std::string::npos);
  std::istringstream lines(table.out); std::string line;
  while (std::getline(lines, line)) assert(line.size() == table.width);
}

static void split_error_fixtures()
{
  std::string warnings, error;
  assert(split_expected_error("", warnings, error) && warnings.empty() && error.empty());
  assert(split_expected_error("Error: bad\ntrace", warnings, error) && warnings.empty() && error == "Error: bad\ntrace");
  assert(split_expected_error("WARNING: line Error: embedded\r\n  Error: indented\r\nmore\r\nError: final\r\ntrace", warnings, error));
  assert(warnings == "WARNING: line Error: embedded\r\n  Error: indented\r\nmore\r\n");
  assert(error == "Error: final\r\ntrace");
  assert(!split_expected_error("warning\n  Error: indented", warnings, error));
  assert(!split_expected_error("\n", warnings, error));
}

static void split_diagnostic_comparisons()
{
  const std::string root = absolute_path(".");
  const std::string dir = root + "/split-errors";
  std::string input = "@warn 'one';\n@warn 'two';\n@error 'bad';\n";
  std::string fixture;
  SassVfs* vfs = sass_vfs_create();
  assert(vfs && sass_vfs_set_byte_limit(vfs, 0) == SASS_VFS_OK && sass_vfs_set_file_limit(vfs, 0) == SASS_VFS_OK);
  assert(sass_vfs_register(vfs, (dir + "/input.scss").c_str(), &input, load_test_string) == SASS_VFS_OK);
  assert(sass_vfs_register(vfs, (dir + "/error").c_str(), &fixture, load_test_string) == SASS_VFS_OK);
  SassCompiler* compiler = sass_make_compiler();
  assert(compiler && sass_compiler_set_vfs(compiler, vfs) == SASS_VFS_OK);
  sass_compiler_set_suppress_stderr(compiler, true);
  sass_compiler_set_logger_colors(compiler, false); sass_compiler_set_logger_unicode(compiler, false);
  sass_compiler_set_precision(compiler, 10); sass_compiler_set_output_style(compiler, SASS_STYLE_EXPANDED);
  sass_compiler_set_work_directory(compiler, dir.c_str()); sass_compiler_add_include_paths(compiler, root.c_str());
  SassImport* entry = sass_make_file_import("input.scss");
  assert(entry); sass_compiler_set_entry_point(compiler, entry); sass_delete_import(entry);
  sass_compiler_parse(compiler); sass_compiler_compile(compiler); sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler) != 0);
  const char* warning_text = sass_compiler_get_warn_string(compiler);
  const SassError* compiler_error = sass_compiler_get_error(compiler);
  assert(warning_text && compiler_error && sass_error_get_formatted(compiler_error));
  const std::string warnings(warning_text), error(sass_error_get_formatted(compiler_error));
  assert(warnings.find("one") != std::string::npos && warnings.find("two") != std::string::npos);
  sass_delete_compiler(compiler);
  Archive archive; archive.hrx = NULL; archive.path = "split-errors"; archive.physical_dir = ".";
  Case test; test.archive = &archive; test.input = "input.scss";
  sass_vfs_delete(vfs);
  const auto run = [&]() {
    SassVfs* fresh = sass_vfs_create();
    assert(fresh && sass_vfs_set_byte_limit(fresh, 0) == SASS_VFS_OK && sass_vfs_set_file_limit(fresh, 0) == SASS_VFS_OK);
    assert(sass_vfs_register(fresh, (dir + "/input.scss").c_str(), &input, load_test_string) == SASS_VFS_OK);
    assert(sass_vfs_register(fresh, (dir + "/error").c_str(), &fixture, load_test_string) == SASS_VFS_OK);
    Result value = run_case(test, root, fresh);
    sass_vfs_delete(fresh); return value;
  };
  fixture = warnings + error;
  assert(run().kind == Result::PASS);
  fixture = error;
  Result result = run();
  assert(result.kind == Result::FAIL && result.detail.find("warning mismatch") != std::string::npos && result.detail.find("formatted error mismatch") == std::string::npos);
  fixture = "WARNING: extra\n" + warnings + error;
  result = run();
  assert(result.kind == Result::FAIL && result.detail.find("warning mismatch") != std::string::npos);
  fixture = warnings + "Error: different\n";
  result = run();
  assert(result.kind == Result::FAIL && result.detail.find("formatted error mismatch") != std::string::npos && result.detail.find("warning mismatch") == std::string::npos);
  fixture = "WARNING: different\nError: different\n";
  result = run();
  assert(result.kind == Result::FAIL && result.detail.find("warning mismatch") != std::string::npos && result.detail.find("formatted error mismatch") != std::string::npos);
  test.options.warning_todo = true;
  result = run();
  assert(result.kind == Result::FAIL && result.detail.find("warning mismatch") == std::string::npos && result.detail.find("formatted error mismatch") != std::string::npos);
  fixture = error;
  assert(run().kind == Result::PASS);
  test.mode = RUN_TODO;
  assert(run().kind == Result::FAIL);
  test.mode = PROBE_TODO;
  assert(run().kind == Result::PASS);
  fixture = warnings + error;
  result = run();
  assert(result.kind == Result::FAIL && result.detail.find("unnecessary todo") != std::string::npos);
  fixture = warnings + "Error: wrong\n";
  assert(run().kind == Result::PASS);
  test.options.todo = true;
  assert(run().kind == Result::TODO);
  fixture = error;
  assert(run().kind == Result::TODO);
  fixture = warnings + error;
  result = run();
  assert(result.kind == Result::FAIL && result.detail.find("unnecessary todo") != std::string::npos);
  test.mode = DEFAULT_TODO;
  assert(run().kind == Result::TODO);
  test.options.todo = false; test.options.warning_todo = false;
  fixture = "warning\n  Error: not a marker\n";
  result = run();
  assert(result.kind == Result::FAIL && result.detail.find("malformed error fixture") != std::string::npos);
  test.options.warning_todo = true; test.mode = PROBE_TODO;
  assert(run().kind == Result::FAIL);
  test.mode = DEFAULT_TODO; test.options.warning_todo = false;
  fixture.clear();
  result = run();
  assert(result.kind == Result::FAIL && result.detail.find("formatted error mismatch") != std::string::npos && result.detail.find("warning mismatch") != std::string::npos);
  input = "a {b: c}\n";
  result = run();
  assert(result.kind == Result::FAIL && result.detail == "expected compilation error");
  test.options.warning_todo = true;
  result = run();
  assert(result.kind == Result::FAIL && result.detail == "expected compilation error");
}

static void diagnostic_normalization_preserves_escapes()
{
  const std::string original = "C:\\work\\root\\input.scss: a\\b\r\nD:\\other\\input.scss\n";
  const std::string expected = "/sass/spec/example\\input.scss: a\\b\nD:\\other\\input.scss";
  assert(normalized_diagnostic(original, "C:/work/root", "/sass/spec/example") == expected);
  assert(normalized_text("a\\b\r\n") != normalized_text("a/b\n"));
  assert(normalized_diagnostic("C:/work/rooted/a", "C:/work/root", "/spec") == "C:/work/rooted/a");
  assert(normalized_diagnostic("differentC:/work/root/a", "C:/work/root", "/spec") == "differentC:/work/root/a");
  assert(normalized_diagnostic("/root/root /root/file x/root/file /rooted", "/root", "/spec") ==
    "/spec/root /spec/file x/root/file /rooted");
  std::string repeated;
  for (size_t i = 0; i < 10000; ++i) repeated += "/root/a\r\n";
  const std::string result = normalized_diagnostic(repeated, "/root", "/spec");
  assert(result.size() == 10000 * 8 - 1);
  assert(result.substr(0, 8) == "/spec/a\n");
}

static void spec_categories()
{
  Archive archive; archive.hrx = NULL;
  Case test; test.archive = &archive; test.dir = "nested";
  archive.files["nested/output.css"] = "";
  assert(spec_category(test) == REGULAR_SPEC);
  archive.files["nested/warning"] = "warning text";
  assert(spec_category(test) == WARNING_SPEC);
  archive.files["nested/warning-libsass"] = "\r\n";
  assert(spec_category(test) == REGULAR_SPEC);
  archive.files["nested/error-libsass"] = "error text";
  assert(spec_category(test) == ERROR_SPEC);
  archive.files["nested/output-libsass.css"] = "";
  assert(spec_category(test) == REGULAR_SPEC);
  archive.files.clear();
  archive.files["nested/error"] = "error text";
  archive.files["nested/warning"] = "warning before error";
  assert(spec_category(test) == ERROR_SPEC);
}

static void end_version_is_unsupported()
{
  Options opt;
  std::string error;
  assert(!options(":end_version: 3.2\n", opt, error));
  assert(error == "unsupported option: end_version");
  error.clear();
  assert(options(":start_version: 3.5\n", opt, error));
  assert(opt.version_skip);
  assert(options(":ignore_for: [libsass]\n:start_version: 3.2\n", opt, error));
  assert(!opt.version_skip && opt.skip);
}

static void metadata_yaml_values()
{
  Options opt;
  std::string error;
  assert(options(":todo: [dart-sass] # libsass\n:ignore_for:\n  - LibSass # libsass\n:warning_todo: [LIBSASS]\n:precision: 8 # libsass\n:output_style: 'compressed' # comment\n", opt, error));
  assert(!opt.todo && !opt.skip && !opt.warning_todo);
  assert(opt.precision == 8 && opt.style == SASS_STYLE_COMPRESSED);
  assert(options(":todo: [\"x,libsass\", other]\n:ignore_for:\n  - 'a#libsass' # comment\n:warning_todo: [foo-libsass-bar]\n", opt, error));
  assert(opt.todo && opt.skip && opt.warning_todo);
  Options quoted;
  assert(options(":todo: ['lib''sass', \"lib\\\"sass\", 'dart#libsass']\n", quoted, error));
  assert(quoted.todo);
  Options escaped;
  assert(options(":todo: [\"lib\\u0073ass\"]\n:warning_todo: [\"lib\\x73ass\"]\n", escaped, error));
  assert(escaped.todo && escaped.warning_todo);
  Options empty;
  assert(options(":todo: [] # libsass\n:warning_todo: [dart-sass,]\n", empty, error));
  assert(!empty.todo && !empty.warning_todo);
  assert(!options(":todo: [dart-sass, [libsass]]\n", empty, error));
  assert(!options(":todo: [\"lib\\qass\"]\n", empty, error));
  assert(!options(":todo: [dart-sass,,libsass]\n", empty, error));
  assert(!options(":todo: [dart-sass: libsass]\n", empty, error));
  assert(!options(":todo: [123]\n", empty, error));
  assert(options(":todo: ['123libsass']\n", empty, error));
  assert(empty.todo);
}

static void progress_formatting()
{
  assert(progress_width(80) == 79);
  assert(progress_width(100) == 79);
  assert(progress_width(40) == 39);
  assert(progress_width(0) == 79);
  assert(progress_width(1) == 0);
  TimingStats timing;
  assert(timing.text() == "avg=n/a max=n/a");
  timing.add(std::chrono::milliseconds(100));
  timing.add(std::chrono::milliseconds(300));
  assert(timing.text() == "avg=200.000ms/spec max=300.000ms");
  const std::string final_line = progress_line(100, 100, 0, "1.0s", timing.text(), 79);
  assert(final_line.find("avg=200.000ms/spec max=300.000ms") != std::string::npos);
  assert(elapsed_text(std::chrono::milliseconds(1234), 3) == "1.234s");
  assert(elapsed_text(std::chrono::milliseconds(1234), 1) == "1.2s");
  assert(progress_line(1, 5, 0, "1.2s", "color/alpha", 60) == "| 1/5     1.2s  fail=0  color/alpha");
  assert(progress_line(1, 5, 2, "1.2s", "color/alpha", 60) == "| 1/5     1.2s  fail=2  color/alpha");
  assert(progress_spinner(std::chrono::milliseconds(0)) == '|');
  assert(progress_spinner(std::chrono::milliseconds(99)) == '|');
  assert(progress_spinner(std::chrono::milliseconds(100)) == '/');
  assert(progress_spinner(std::chrono::milliseconds(200)) == '-');
  assert(progress_spinner(std::chrono::milliseconds(300)) == '\\');
  assert(progress_spinner(std::chrono::milliseconds(400)) == '|');
  assert(progress_line(1, 5, 0, "1.2s", "active", 60, '/')[0] == '/');
  assert(progress_line(5, 5, 0, "1.2s", "avg=240.000ms/spec", 60, ' ').substr(0, 2) == "  ");
  const std::string early = progress_line(9, 100, 0, "9.9s", "active", 60);
  const std::string later = progress_line(100, 100, 10, "1000.0s", "active", 60);
  assert(early.substr(0, 9) == "|   9/100");
  assert(later.substr(0, 9) == "| 100/100");
  assert(early.find("fail=") == later.find("fail="));
  assert(early.find("fail=0    active") != std::string::npos);
  assert(later.find("fail=10   active") != std::string::npos);
  assert(early.find("active") == later.find("active"));
  assert(early.size() == later.size());
  const std::string name = "core_functions/color/very_long_archive_name.hrx:invalid_argument";
  for (short columns = 1; columns <= 200; ++columns) {
    const size_t width = progress_width(columns);
    const std::string line = progress_line(1000000, 1000000, 1000000, "123456.7s", name, width);
    assert(line.size() <= width && line.size() <= 79);
  }
  const std::string shortened = progress_line(10, 100, 0, "1.2s", name, 56);
  assert(shortened.size() == 56 && shortened.find("...") != std::string::npos);
  assert(shortened.substr(shortened.size() - 16) == "invalid_argument");
  assert(shorten_progress("bad\r\n\t\033name", 60) == "bad????name");
}

static std::string test_executable;
static std::string test_cli_log = "runner-cli-output.txt";

FILE* open_binary(const std::string& path, bool write) {
#ifdef _WIN32
  std::wstring name = hrx_fs::wide(path);
  return name.empty() ? NULL : _wfopen(name.c_str(), write ? L"wb" : L"rb");
#else
  return std::fopen(path.c_str(), write ? "wb" : "rb");
#endif
}
static void cli_file(std::vector<hrx_fs::CreatedPath>& created, const std::string& path, const char* text)
{
  int fd = hrx_fs::create_file(path);
  assert(fd >= 0);
  created.push_back(hrx_fs::CreatedPath{path, false});
  assert(hrx_fs::close_fd(fd) == 0);
  FILE* f = open_binary(path, true);
  assert(f != NULL);
  assert(std::fwrite(text, 1, std::strlen(text), f) == std::strlen(text));
  assert(std::fclose(f) == 0);
}

static int cli_run_process(const std::string& args, std::string& output)
{
  const std::string& log = test_cli_log;
  assert(file_exists(log) == 0);
  std::string command = "\"" + test_executable + "\" --cli-test " + args + " > " + log + " 2>&1";
#ifdef _WIN32
  command = "\"" + command + "\"";
#endif
  int status = std::system(command.c_str());
  assert(read_file(log, output));
  assert(std::remove(log.c_str()) == 0);
  return status;
}

static int cli_run(const std::string& args, std::string& output, bool terminal = false)
{
  // Exercise the real CLI entry repeatedly without an extra shell and process per invocation.
  // Quoting and exit behavior are also tested through cli_run_process.
  std::vector<std::string> tokens(1, test_executable);
  std::string token;
  bool quoted = false, started = false;
  for (size_t i = 0; i < args.size(); ++i) {
    if (args[i] == '"') { quoted = !quoted; started = true; }
    else if (args[i] == ' ' && !quoted) {
      if (started) { tokens.push_back(token); token.clear(); started = false; }
    } else { token += args[i]; started = true; }
  }
  assert(!quoted);
  if (started) tokens.push_back(token);
  std::vector<char*> argv;
  for (size_t i = 0; i < tokens.size(); ++i) argv.push_back(const_cast<char*>(tokens[i].c_str()));
  const int argc = static_cast<int>(argv.size());
  argv.push_back(NULL);
  test_capture_cli = true;
  test_force_terminal = terminal;
  test_timing_text.clear();
  std::ostringstream capture;
  std::streambuf* old_out = std::cout.rdbuf(capture.rdbuf());
  std::streambuf* old_err = std::cerr.rdbuf(capture.rdbuf());
  int status = sass_spec_runner_entry(argc, argv.data());
  std::cout.rdbuf(old_out);
  std::cerr.rdbuf(old_err);
  test_capture_cli = false;
  test_force_terminal = false;
  output = capture.str();
  return status;
}

static void test_worker_mode(const char* mode)
{
#ifdef _WIN32
  _putenv_s("SASS_SPEC_TEST_WORKER", mode);
#else
  if (*mode) setenv("SASS_SPEC_TEST_WORKER", mode, 1);
  else unsetenv("SASS_SPEC_TEST_WORKER");
#endif
}

static int fake_worker(const std::string& mode)
{
#ifdef _WIN32
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  if (mode.compare(0, 8, "timeout-") == 0) {
    if (mode == "timeout-startup-delay") std::this_thread::sleep_for(std::chrono::milliseconds(1600));
    if (mode == "timeout-case" || mode == "timeout-protocol" || mode == "timeout-startup") {
      FILE* marker = std::fopen((mode + ".marker").c_str(), "wb");
      if (!marker || std::fclose(marker) != 0) return 1;
    }
    if (mode != "timeout-startup") {
      if (!write_number(stdout, 0) || !write_number(stdout, CASE_STARTED) ||
          !write_string(stdout, "") || std::fflush(stdout) != 0) return 1;
      if (mode == "timeout-protocol" && (std::fputc(0, stdout) == EOF || std::fflush(stdout) != 0)) return 1;
    }
    if (mode == "timeout-case" || mode == "timeout-protocol" || mode == "timeout-startup") {
      // Only the watchdog can end a deliberately stalled worker.
      for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    // Exceed the ordinary case limit while remaining below the raised limit.
    if (mode != "timeout-startup-delay") std::this_thread::sleep_for(std::chrono::milliseconds(1600));
    return write_number(stdout, 0) && write_number(stdout, Result::PASS) &&
      write_string(stdout, "") && write_duration(stdout, 1600000000) && std::fflush(stdout) == 0 ? 0 : 1;
  }
  if (mode == "large") {
    std::string detail(1024 * 1024, 'x');
    return write_number(stdout, 0) && write_number(stdout, Result::FAIL) &&
      write_string(stdout, detail) && write_duration(stdout, 100000000) && std::fflush(stdout) == 0 ? 0 : 1;
  }
  if (!write_number(stdout, 0) || !write_number(stdout, Result::PASS) ||
      !write_string(stdout, "") || !write_duration(stdout, 100000000) || std::fflush(stdout) != 0) return 1;
  if (mode == "crash") return 3;
  if (mode == "duplicate-start" || mode == "unfinished-start") {
    write_number(stdout, 1); write_number(stdout, CASE_STARTED); write_string(stdout, "");
    write_number(stdout, mode == "duplicate-start" ? 1 : 2);
    write_number(stdout, mode == "duplicate-start" ? CASE_STARTED : Result::PASS);
    write_string(stdout, "");
    if (mode != "duplicate-start") write_duration(stdout, 100000000);
    std::fflush(stdout); return 0;
  }
  if (mode == "truncated") { write_number(stdout, 1); std::fflush(stdout); return 0; }
  if (mode == "oversized") {
    write_number(stdout, 1); write_number(stdout, Result::FAIL);
    write_number(stdout, 64u * 1024u * 1024u + 1); std::fflush(stdout); return 0;
  }
  if (mode == "invalid-index") {
    write_number(stdout, 999999); write_number(stdout, Result::PASS); write_string(stdout, ""); std::fflush(stdout); return 0;
  }
  if (mode == "duplicate") {
    write_number(stdout, 0); write_number(stdout, Result::PASS); write_string(stdout, ""); write_duration(stdout, 100000000); std::fflush(stdout); return 0;
  }
  return 1;
}

static void cli_fixture(std::vector<hrx_fs::CreatedPath>& created, const std::string& root)
{
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* dirs[] = { "good", "bad", "-dash" };
  for (size_t i = 0; i < 3; ++i) {
    std::string dir = root + "/" + dirs[i];
    assert(hrx_fs::create_dir(dir) == 0);
    created.push_back(hrx_fs::CreatedPath{dir, true});
    cli_file(created, dir + "/input.scss", "a {b: c}\n");
    cli_file(created, dir + "/output.css", i == 1 ? "wrong\n" : "a {\n  b: c;\n}\n");
  }
}

static void cli_subprocess_output()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-cli-fixture";
  cli_fixture(created, root);
  std::string out;
  assert(cli_run_process("--help", out) == 0 && out.find("usage: test-specs ") != std::string::npos);
  assert(out.find("--work-dir") == std::string::npos);
  assert(out.find("Perl") == std::string::npos && out.find("perl") == std::string::npos);
  const std::string help_output = normalized_text(out);
  assert(help_output.find("Selection:\n  [PATH ...]") != std::string::npos);
  assert(help_output.find("--filter TEXT matches a case-sensitive substring of the full spec test name.") != std::string::npos);
  assert(help_output.find("[PATH ... | FILTER]") == std::string::npos);
  assert(help_output.find("Root defaults to ./sass-spec/spec, or $SASS_SPEC_PATH/spec if set.") != std::string::npos);
  assert(help_output.find("Examples:\n  Run all cases, including todos, with 24 workers:\n"
    "    test-specs --run-todo -j24\n"
    "  Run a directory and an archive:\n"
    "    test-specs directives/import core_functions/color/alpha.hrx\n"
    "  Filter cases within the color directory:\n"
    "    test-specs --filter \"alpha\" core_functions/color\n"
    "  Probe todos matching a filter across the entire root:\n"
    "    test-specs --probe-todo --filter=\"precision\"") != std::string::npos);
  assert(help_output.find("quotes are handled") == std::string::npos);
  assert(cli_run("--unknown", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(cli_run("--work-dir=runner-cli-work", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(cli_run("-w runner-cli-work", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(file_exists("runner-cli-work") == 0);
  assert(cli_run("--jobs", out) != 0 && out.find("requires an argument") != std::string::npos);
  assert(cli_run("--jobs=0", out) != 0 && out.find("1 to 256") != std::string::npos);
  assert(help_output.find("--timeout") != std::string::npos);
  const char* invalid_timeout[] = { "-1", "+1", "1.5", "abc", "999999999999999999999" };
  for (size_t i = 0; i < sizeof(invalid_timeout) / sizeof(invalid_timeout[0]); ++i)
    assert(cli_run(std::string("--timeout=") + invalid_timeout[i], out) != 0 && out.find("--timeout must") != std::string::npos);
  assert(cli_run("--timeout", out) != 0 && out.find("requires an argument") != std::string::npos);
  assert(help_output.find("--protocol-timeout") != std::string::npos);
  const char* invalid_protocol[] = { "0", "-1", "+1", "1.5", "abc", "999999999999999999999" };
  for (size_t i = 0; i < sizeof(invalid_protocol) / sizeof(invalid_protocol[0]); ++i)
    assert(cli_run(std::string("--protocol-timeout=") + invalid_protocol[i], out) != 0 && out.find("--protocol-timeout must") != std::string::npos);
  assert(cli_run("--protocol-timeout", out) != 0 && out.find("requires an argument") != std::string::npos);
  assert(cli_run("--protocol-timeout=", out) != 0);
  const std::string common = "--root=runner-cli-fixture ";
  assert(cli_run(common + "--jobs=2", out) != 0);
  assert(out.find("FAIL bad: CSS mismatch\n+") != std::string::npos);
  assert(out.find("| expected") != std::string::npos && out.find("| actual") != std::string::npos);
  assert(out.find("wrong") != std::string::npos && out.find("a {") != std::string::npos);
  assert(out.find("PASS ") == std::string::npos && normalized_text(out).find('\r') == std::string::npos);
  assert(out.find("cases=3 pass=2 fail=1") != std::string::npos);
  assert(cli_run_process(common + "--filter=bad --jobs=1", out) != 0);
  assert(normalized_text(out).find("CSS mismatch\n+" + std::string(77, '-') + "+\n") != std::string::npos);
  assert(out.find("cases=1 pass=0 fail=1") != std::string::npos);
  assert(out.find("avg=") == std::string::npos && out.find("max=") == std::string::npos);
  assert(cli_run("-r runner-cli-fixture -j 1 -v -- -dash", out) == 0);
  assert(out.find("PASS -dash") != std::string::npos && normalized_text(out).find('\r') == std::string::npos);
  assert(cli_run(common + "--filter=good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "--filter=GOOD", out) != 0);
  assert(out.find("cases=0") != std::string::npos);
  assert(cli_run_process(common + "--filter \"good\"", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run_process(common + "--filter=\"good\"", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "ood", out) != 0 && out.find("not an archive or directory: ood") != std::string::npos);
  assert(cli_run(common + "--filter ood", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "--filter good good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "--filter good ood", out) != 0 && out.find("not an archive or directory: ood") != std::string::npos);
  assert(cli_run(common + "-f good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(hrx_fs::cleanup(created));
}

static void cli_diagnostic_diffs()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-diffs-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* archive =
    "<===> warning/input.scss\n@warn 'actual';\na {b: c}\n"
    "<===> warning/output.css\na {\n  b: c;\n}\n"
    "<===> warning/warning\nexpected warning\n"
    "<===> error/input.scss\n@warn 'before';\n@error 'actual';\n"
    "<===> error/error\nexpected warning\nError: expected error\n";
  cli_file(created, root + "/diffs.hrx", archive);
  std::string out;
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1" : "-j2";
    assert(cli_run("--root=runner-diffs-fixture " + j, out) != 0);
    assert(out.find("FAIL diffs.hrx:warning: warning mismatch\n+") != std::string::npos);
    assert(out.find("FAIL diffs.hrx:error: warning mismatch\n+") != std::string::npos);
    assert(out.find("formatted error mismatch\n+") != std::string::npos);
    assert(out.find("expected warning") != std::string::npos && out.find("expected error") != std::string::npos);
    assert(out.find("WARNING:") != std::string::npos && out.find("Error: ") != std::string::npos);
    assert(out.find("cases=2 pass=0 fail=2") != std::string::npos);
    assert(cli_run("--root=runner-diffs-fixture " + j + " --filter=diffs.hrx:error", out) != 0);
    assert(out.find("warning mismatch\n+") != std::string::npos && out.find("formatted error mismatch\n+") != std::string::npos);
    assert(out.find("cases=1 pass=0 fail=1") != std::string::npos);
  }
  assert(cli_run_process("--root=runner-diffs-fixture --filter=diffs.hrx:error -j2", out) != 0);
  assert(out.find("warning mismatch") != std::string::npos && out.find("formatted error mismatch") != std::string::npos);
  assert(out.find("cases=1 pass=0 fail=1") != std::string::npos);
  test_diff_columns = static_cast<unsigned int>(SassTextDiff::display_width(true, 40));
  assert(cli_run("--root=runner-diffs-fixture -j2", out) != 0);
  assert(out.find("warning mismatch\n+" + std::string(37, '-') + "+\n") != std::string::npos);
  assert(out.find("| E 1 - expected warning") != std::string::npos);
  assert(out.find("| A 1 + WARNING:") != std::string::npos);
  assert(out.find("cases=2 pass=0 fail=2") != std::string::npos);
  test_diff_columns = 0;
  assert(hrx_fs::cleanup(created));
}

static void cli_split_errors()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-split-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* correct = "Error: \"bad\"\n  ,\n1 | @error \"bad\";\n  | ^^^^^^^^^^^^\n  '\n  input.scss 1:1  root stylesheet\n";
  std::string archive = "<===> pass/input.scss\n@error \"bad\";\n<===> pass/error\n" + std::string(correct) +
    "<===> warning/input.scss\n@error \"bad\";\n<===> warning/error\nWARNING: missing\n" + correct +
    "<===> warning/options.yml\n:warning_todo: [libsass]\n"
    "<===> error/input.scss\n@error \"bad\";\n<===> error/error\nError: different\n"
    "<===> error/options.yml\n:warning_todo: [libsass]\n"
    "<===> malformed/input.scss\n@error \"bad\";\n<===> malformed/error\n  Error: indented\n"
    "<===> malformed/options.yml\n:warning_todo: [libsass]\n"
    "<===> empty/input.scss\n@error \"bad\";\n<===> empty/error\n"
    "<===> status/input.scss\na {b: c}\n<===> status/error\n";
  cli_file(created, root + "/split.hrx", archive.c_str());
  std::string out;
  const std::string common = "--root=runner-split-fixture -j2 --verbose --filter=split.hrx:";
  assert(cli_run(common + "pass", out) == 0 && out.find("PASS split.hrx:pass") != std::string::npos);
  assert(cli_run(common + "warning", out) == 0 && out.find("PASS split.hrx:warning") != std::string::npos);
  assert(cli_run(common + "warning --run-todo", out) != 0 && out.find("warning mismatch") != std::string::npos && out.find("formatted error mismatch") == std::string::npos);
  assert(cli_run(common + "warning --probe-todo", out) == 0 && out.find("PASS split.hrx:warning") != std::string::npos);
  assert(cli_run(common + "error", out) != 0 && out.find("formatted error mismatch") != std::string::npos);
  assert(cli_run(common + "error --probe-todo", out) == 0 && out.find("PASS split.hrx:error") != std::string::npos);
  assert(cli_run(common + "malformed --probe-todo", out) != 0 && out.find("malformed error fixture") != std::string::npos);
  assert(cli_run(common + "empty", out) != 0 && out.find("formatted error mismatch") != std::string::npos);
  assert(cli_run(common + "status", out) != 0 && out.find("expected compilation error") != std::string::npos);
  assert(hrx_fs::cleanup(created));
}

static void cli_attached_options()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-attached-fixture";
  cli_fixture(created, root);
  const std::string common = "--root=" + root + " ";
  std::string out;
  assert(cli_run("-rrunner-attached-fixture -j24 -fgood", out) == 0);
  assert(out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run("-rrunner-attached-fixture -vj2 -fgood", out) == 0);
  assert(out.find("PASS good") != std::string::npos);
  const size_t elapsed = out.rfind(" elapsed=");
  assert(elapsed != std::string::npos);
  const char* timing = out.c_str() + elapsed + 9;
  char* timing_end = NULL;
  assert(std::strtod(timing, &timing_end) >= 0 && timing_end != timing);
  assert(normalized_text(timing_end) == "s");
  assert(out.find("peak-workers=") == std::string::npos);
  assert(out.find("avg=") == std::string::npos && out.find("max=") == std::string::npos);
  assert(normalized_text(out).find("todo=0\nregular=1 warnings=0 errors=0") != std::string::npos);
  const std::string attached_output = out.substr(0, elapsed);
  assert(cli_run(common + "--verbose --jobs=2 --filter=good", out) == 0);
  assert(out.substr(0, out.rfind(" elapsed=")) == attached_output);
  assert(cli_run(common + "-vj 2 -fgood", out) == 0 && out.find("PASS good") != std::string::npos);
  assert(cli_run(common + "-j=2 -fgood", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run("-vh", out) == 0 && out.find("usage: test-specs") != std::string::npos);
  assert(cli_run(common + "-j-1", out) != 0 && out.find("1 to 256") != std::string::npos);
  assert(cli_run(common + "-j0", out) != 0 && out.find("1 to 256") != std::string::npos);
  assert(cli_run(common + "-xj24", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(cli_run(common + "-j --", out) != 0 && out.find("requires an argument") != std::string::npos);
  assert(cli_run(common + "-v -- -dash", out) == 0 && out.find("PASS -dash") != std::string::npos);
  assert(cli_run(common + "--unpack-once", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(hrx_fs::cleanup(created));
}

static void cli_worker_failures()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-failures-fixture";
  cli_fixture(created, root);
  const std::string common = "--root=" + root + " ";
  std::string out;
  const char* broken[] = { "crash", "truncated", "oversized", "duplicate", "invalid-index", "duplicate-start", "unfinished-start" };
  for (size_t i = 0; i < sizeof(broken) / sizeof(broken[0]); ++i) {
    test_worker_mode(broken[i]);
    assert(cli_run(common + "--jobs=1 --verbose", out) != 0);
    assert(out.find("PASS -dash") != std::string::npos);
    assert(out.find("worker did not return a result") != std::string::npos);
    assert(out.find("worker 0 failed") != std::string::npos);
    assert(out.find("cases=3 pass=1 fail=2 skip=0 unsupported=0 todo=0") != std::string::npos);
    assert(test_timing_text == "avg=100.000ms/spec max=100.000ms");
  }
  test_worker_mode("crash");
  assert(cli_run(common + "--jobs=1 --filter=-dash", out) != 0);
  assert(out.find("worker 0 failed") != std::string::npos);
  assert(out.find("cases=1 pass=1 fail=0 skip=0 unsupported=0 todo=0") != std::string::npos);
  test_worker_mode("large");
  assert(cli_run(common + "--jobs=1", out) != 0);
  assert(out.find(std::string(1024 * 1024, 'x')) != std::string::npos);
  test_worker_mode("");
  assert(hrx_fs::cleanup(created));
}

static void cli_deadline(const char* mode)
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string kind(mode), root = "runner-" + kind, marker = kind + ".marker";
  assert(file_exists(marker) == 0);
  assert(case_timeout_duration(30) == std::chrono::seconds(30));
  assert(test_protocol_milliseconds == 30000);
  cli_fixture(created, root);
  test_case_milliseconds = 1000;
  test_protocol_milliseconds = 2000;
  test_worker_mode(mode);
  std::string output;
  const std::string common = "--root=" + root + " --jobs=1 --verbose ";
  if (kind == "timeout-case" || kind == "timeout-protocol") {
    assert(cli_run(common + (kind == "timeout-case" ? "--timeout=1" : "--timeout=0"), output) != 0);
    assert(output.find(std::string("FAIL -dash: ") + (kind == "timeout-case" ?
      "case timed out after 1 seconds" : "worker protocol timed out")) != std::string::npos);
    assert(output.find("PASS good") != std::string::npos);
    assert(test_timing_text.find("avg=n/a") == std::string::npos);
    const size_t max_pos = test_timing_text.rfind("max=");
    assert(max_pos != std::string::npos);
    assert(std::strtod(test_timing_text.c_str() + max_pos + 4, NULL) >= (kind == "timeout-case" ? 1000.0 : 2000.0));
    assert(std::remove(marker.c_str()) == 0);
    assert(cli_run(common + (kind == "timeout-case" ? "--timeout=7" : "--timeout=0") + " --protocol-timeout=5", output) != 0);
    assert(output.find(std::string("FAIL -dash: ") + (kind == "timeout-case" ?
      "case timed out after 7 seconds" : "worker protocol timed out")) != std::string::npos);
    assert(output.find("PASS good") != std::string::npos);
    assert(std::remove(marker.c_str()) == 0);
    const char* excluded[] = { ":ignore_for: [libsass]\n", ":todo: [libsass]\n", ":end_version: 3.2\n" };
    const std::string options_path = root + "/-dash/options.yml";
    for (size_t i = 0; i < sizeof(excluded) / sizeof(excluded[0]); ++i) {
      cli_file(created, options_path, excluded[i]);
      assert(cli_run(common + "--filter=-dash " + (kind == "timeout-case" ? "--timeout=1" : "--timeout=0"), output) != 0);
      assert(output.find("cases=1 pass=0 fail=1 skip=0 unsupported=0 todo=0") != std::string::npos);
      assert(test_timing_text == "avg=n/a max=n/a");
      assert(std::remove(marker.c_str()) == 0);
      assert(std::remove(options_path.c_str()) == 0);
      created.pop_back();
    }
  } else if (kind == "timeout-startup") {
    assert(cli_run(common + "--timeout=0 --filter=good", output) == 0);
    assert(output.find("PASS good") != std::string::npos);
    assert(std::remove(marker.c_str()) == 0);
  } else if (kind == "timeout-watchdog") {
    test_fail_watchdog = true;
    assert(cli_run(common + "--filter=good", output) != 0);
    assert(output.find("cannot create watchdog: injected watchdog failure") != std::string::npos);
    assert(output.find("worker 0 failed") != std::string::npos);
    assert(test_timing_text == "avg=n/a max=n/a");
    test_fail_watchdog = false;
  } else if (kind == "timeout-startup-delay") {
    assert(cli_run(common + "--timeout=0 --protocol-timeout=1 --filter=good", output) != 0);
    assert(output.find("worker 0 failed") != std::string::npos);
    assert(output.find("worker did not return a result") != std::string::npos);
    assert(cli_run(common + "--timeout=0 --protocol-timeout=10 --filter=good", output) == 0);
    assert(output.find("PASS good") != std::string::npos);
  } else {
    test_protocol_milliseconds = 10000;
    assert(cli_run(common + (kind == "timeout-disabled" ? "--timeout=0" : "--timeout=10") + " --filter=good", output) == 0);
    assert(output.find("PASS good") != std::string::npos);
  }
  test_worker_mode("");
  test_case_milliseconds = 1000;
  test_protocol_milliseconds = 30000;
  assert(hrx_fs::cleanup(created));
}

static void cli_timeout_case() { cli_deadline("timeout-case"); }
static void cli_timeout_protocol() { cli_deadline("timeout-protocol"); }
static void cli_timeout_disabled() { cli_deadline("timeout-disabled"); }
static void cli_timeout_raised() { cli_deadline("timeout-raised"); }
static void cli_timeout_startup() { cli_deadline("timeout-startup"); }
static void cli_timeout_startup_delay() { cli_deadline("timeout-startup-delay"); }
static void cli_timeout_watchdog() { cli_deadline("timeout-watchdog"); }

static void cli_todo_modes()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-todo-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* archive =
    "<===> todo-fail/options.yml\n:todo: [libsass]\n"
    "<===> todo-fail/input.scss\na {b: c}\n<===> todo-fail/output.css\nwrong\n"
    "<===> todo-pass/options.yml\n:todo: [libsass]\n"
    "<===> todo-pass/input.scss\na {b: c}\n<===> todo-pass/output.css\na {\n  b: c;\n}\n"
    "<===> ignored/options.yml\n:ignore_for: [libsass]\n:todo: [libsass]\n"
    "<===> ignored/input.scss\na {b: c}\n<===> ignored/output.css\nwrong\n"
    "<===> warning-fail/options.yml\n:warning_todo: [libsass]\n"
    "<===> warning-fail/input.scss\na {b: c}\n<===> warning-fail/output.css\na {\n  b: c;\n}\n<===> warning-fail/warning-libsass\nwrong\n"
    "<===> warning-pass/options.yml\n:warning_todo: [libsass]\n"
    "<===> warning-pass/input.scss\na {b: c}\n<===> warning-pass/output.css\na {\n  b: c;\n}\n"
    "<===> warning-css/options.yml\n:warning_todo: [libsass]\n"
    "<===> warning-css/input.scss\na {b: c}\n<===> warning-css/output.css\nwrong\n"
    "<===> ordinary/input.scss\na {b: c}\n<===> ordinary/output.css\na {\n  b: c;\n}\n"
    "<===> unsupported/options.yml\n:end_version: 3.2\n"
    "<===> unsupported/input.scss\na {b: c}\n<===> unsupported/output.css\nwrong\n";
  cli_file(created, root + "/modes.hrx", archive);
  const std::string common = "--root=runner-todo-fixture --verbose ";
  std::string out;
  test_worker_mode("timing");
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run(common + j, out) != 0);
    assert(out.find("TODO modes.hrx:todo-fail") != std::string::npos);
    assert(out.find("TODO modes.hrx:todo-pass") != std::string::npos);
    assert(out.find("SKIP modes.hrx:ignored") != std::string::npos);
    assert(out.find("cases=8 pass=3 fail=1 skip=1 unsupported=1 todo=2") != std::string::npos);
    assert(test_timing_text == "avg=575.000ms/spec max=800.000ms");
    assert(cli_run(common + j + "--run-todo", out) != 0);
    assert(out.find("cases=8 pass=3 fail=3 skip=1 unsupported=1 todo=0") != std::string::npos);
    assert(test_timing_text == "avg=500.000ms/spec max=800.000ms");
    assert(cli_run(common + j + "--probe-todo", out) != 0);
    assert(out.find("FAIL modes.hrx:todo-pass: unnecessary todo") != std::string::npos);
    assert(out.find("FAIL modes.hrx:warning-pass: unnecessary todo") != std::string::npos);
    assert(out.find("PASS modes.hrx:warning-css") != std::string::npos);
    assert(out.find("cases=8 pass=3 fail=2 skip=1 unsupported=1 todo=1") != std::string::npos);
    assert(test_timing_text == "avg=500.000ms/spec max=800.000ms");
    assert(cli_run("--root=runner-todo-fixture " + j, out, true) != 0);
    const std::string metrics = "avg=575.000ms/spec max=800.000ms";
    const size_t avg = out.find(metrics);
    const size_t summary = out.find("cases=8 pass=3 fail=1 skip=1 unsupported=1 todo=2");
    assert(avg != std::string::npos && summary != std::string::npos && avg < summary);
    assert(out.find("avg=", avg + metrics.size()) == std::string::npos && out.find("max=", avg + metrics.size()) == std::string::npos);
    assert(cli_run("--root=runner-todo-fixture " + j, out) != 0);
    assert(out.find("avg=") == std::string::npos && out.find("max=") == std::string::npos);
    assert(cli_run(common + j, out, true) != 0);
    assert(out.find("avg=") == std::string::npos && out.find("max=") == std::string::npos);
  }
  assert(cli_run(common + "--filter=ignored", out) == 0);
  assert(test_timing_text == "avg=n/a max=n/a");
  assert(cli_run("--root=runner-todo-fixture --filter=ignored", out, true) == 0);
  assert(out.find("avg=n/a max=n/a") != std::string::npos);
  assert(cli_run(common + "--filter=todo-fail", out) == 0);
  assert(out.find("todo=1") != std::string::npos && test_timing_text == "avg=n/a max=n/a");
  assert(cli_run(common + "--filter=unsupported", out) != 0);
  assert(out.find("unsupported=1") != std::string::npos && test_timing_text == "avg=n/a max=n/a");
  assert(cli_run(common + "--filter=no-such-case", out) != 0);
  assert(out.find("cases=0 pass=0 fail=0 skip=0 unsupported=0 todo=0") != std::string::npos);
  assert(test_timing_text == "avg=n/a max=n/a");
  assert(cli_run("--root=runner-todo-fixture --filter=no-such-case", out, true) != 0);
  assert(out.find("avg=") == std::string::npos && out.find("max=") == std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=todo-fail", out) == 0);
  assert(out.find("todo=1") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=todo-pass", out) != 0);
  assert(cli_run(common + "--run-todo --filter=todo-pass", out) == 0);
  assert(cli_run(common + "--run-todo --filter=todo-fail", out) != 0);
  assert(cli_run(common + "--run-todo --probe-todo", out) != 0 && out.find("conflict") != std::string::npos);
  assert(cli_run(common + "--run-todo=invalid", out) != 0);
  test_worker_mode("");
  assert(hrx_fs::cleanup(created));
}

static void cli_todo_overrides()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-todo-extra-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const std::string common = "--root=" + root + " --verbose ";
  std::string out;
  const char* extra =
    "<===> options.yml\n:todo: [libsass]\n"
    "<===> override/input.scss\na {b: c}\n"
    "<===> override/output.css\nwrong\n"
    "<===> override/output-libsass.css\na {\n  b: c;\n}\n"
    "<===> both/options.yml\n:warning_todo: [libsass]\n"
    "<===> both/input.scss\na {b: c}\n<===> both/output.css\nwrong\n"
    "<===> version/options.yml\n:start_version: 3.5\n"
    "<===> version/input.scss\na {b: c}\n<===> version/output.css\nwrong\n"
    "<===> error/input.scss\n@error \"bad\";\n"
    "<===> error/error\nwrong\n"
    "<===> error/error-libsass\nError: \"bad\"\n  ,\n1 | @error \"bad\";\n  | ^^^^^^^^^^^^\n  '\n  input.scss 1:1  root stylesheet\n";
  cli_file(created, root + "/extra.hrx", extra);
  assert(cli_run(common + "--run-todo --filter=extra.hrx:override", out) == 0);
  assert(out.find("PASS extra.hrx:override") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=extra.hrx:override", out) != 0);
  assert(out.find("unnecessary todo") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=extra.hrx:both", out) == 0);
  assert(out.find("TODO extra.hrx:both") != std::string::npos);
  assert(cli_run(common + "--run-todo --filter=extra.hrx:error", out) == 0);
  assert(out.find("PASS extra.hrx:error") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=extra.hrx:error", out) != 0);
  assert(out.find("unnecessary todo") != std::string::npos);
  assert(cli_run(common + "--probe-todo --filter=extra.hrx:version", out) == 0);
  assert(out.find("SKIP extra.hrx:version") != std::string::npos);
  assert(hrx_fs::cleanup(created));
}

static void cli_conflicting_expectations()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-conflicts-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* archive =
    "<===> canonical/options.yml\n:todo: [libsass]\n"
    "<===> canonical/input.scss\na {b: c}\n<===> canonical/output.css\na { b: c; }\n"
    "<===> canonical/error\nerror\n<===> canonical/output-libsass.css\na {\n  b: c;\n}\n"
    "<===> specific/options.yml\n:warning_todo: [libsass]\n"
    "<===> specific/input.scss\na {b: c}\n<===> specific/output-libsass.css\na {\n  b: c;\n}\n"
    "<===> specific/error-libsass\nerror\n<===> specific/output.css\na {\n  b: c;\n}\n"
    "<===> cross/input.scss\na {b: c}\n<===> cross/error\nerror\n"
    "<===> cross/output-libsass.css\na {\n  b: c;\n}\n";
  cli_file(created, root + "/conflicts.hrx", archive);
  std::string out;
  const std::string common = "--root=runner-conflicts-fixture --verbose ";
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run(common + j + "--probe-todo", out) != 0);
    assert(out.find("FAIL conflicts.hrx:canonical: conflicting output.css and error") != std::string::npos);
    assert(out.find("FAIL conflicts.hrx:specific: conflicting output-libsass.css and error-libsass") != std::string::npos);
    assert(out.find("PASS conflicts.hrx:cross") != std::string::npos);
    assert(cli_run(common + j + "--run-todo", out) != 0);
    assert(out.find("cases=3 pass=1 fail=2") != std::string::npos);
  }
  assert(cli_run(common + "--filter=canonical", out) == 0);
  assert(out.find("TODO conflicts.hrx:canonical") != std::string::npos);
  assert(hrx_fs::cleanup(created));
}

static void cli_missing_expectations()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-missing-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* archive =
    "<===> ordinary/input.scss\na {b: c}\n"
    "<===> todo/options.yml\n:todo: [libsass]\n<===> todo/input.scss\na {b: c}\n"
    "<===> warning/options.yml\n:warning_todo: [libsass]\n<===> warning/input.scss\n@error 'bad';\n"
    "<===> both/options.yml\n:todo: [libsass]\n:warning_todo: [libsass]\n<===> both/input.scss\na {b: c}\n";
  cli_file(created, root + "/missing.hrx", archive);
  const std::string common = "--root=runner-missing-fixture --verbose ";
  std::string out;
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run(common + j, out) != 0);
    assert(out.find("cases=4 pass=0 fail=2 skip=0 unsupported=0 todo=2") != std::string::npos);
    assert(cli_run(common + j + "--run-todo", out) != 0);
    assert(out.find("cases=4 pass=0 fail=4 skip=0 unsupported=0 todo=0") != std::string::npos);
    assert(cli_run(common + j + "--probe-todo", out) != 0);
    assert(out.find("FAIL missing.hrx:ordinary: missing expected output or error") != std::string::npos);
    assert(out.find("TODO missing.hrx:todo") != std::string::npos);
    assert(out.find("TODO missing.hrx:both") != std::string::npos);
    assert(out.find("PASS missing.hrx:warning") != std::string::npos);
    assert(out.find("cases=4 pass=1 fail=1 skip=0 unsupported=0 todo=2") != std::string::npos);
  }
  assert(cli_run(common + "--probe-todo --filter=warning", out) == 0);
  assert(hrx_fs::cleanup(created));
}

static void cli_metadata_values()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-metadata-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  cli_file(created, root + "/options.yml", ":ignore_for: [dart-sass] # libsass\n:precision: 5 # comment\n");
  const char* archive =
    "<===> options.yml\n:todo:\n  - LibSass # libsass\n:output_style: 'compressed' # comment\n"
    "<===> ordinary/input.scss\na {b: c}\n<===> ordinary/output.css\na{b:c}\n"
    "<===> flagged/options.yml\n:todo: [\"lib\\u0073ass\"]\n"
    "<===> flagged/input.scss\na {b: c}\n<===> flagged/output.css\nwrong\n"
    "<===> mapping/options.yml\n:todo: [dart-sass: libsass]\n"
    "<===> mapping/input.scss\na {b: c}\n<===> mapping/output.css\nwrong\n";
  cli_file(created, root + "/metadata.hrx", archive);
  const std::string common = "--root=runner-metadata-fixture --verbose ";
  std::string out;
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run(common + j, out) != 0);
    assert(out.find("PASS metadata.hrx:ordinary") != std::string::npos);
    assert(out.find("TODO metadata.hrx:flagged") != std::string::npos);
    assert(out.find("UNSUPPORTED metadata.hrx:mapping") != std::string::npos);
    assert(cli_run(common + j + "--probe-todo --filter=flagged", out) == 0);
    assert(out.find("TODO metadata.hrx:flagged") != std::string::npos);
  }
  assert(hrx_fs::cleanup(created));
}

static void cli_version_override()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-version-fixture";
  assert(hrx_fs::create_dir(root) == 0);
  created.push_back(hrx_fs::CreatedPath{root, true});
  const char* archive =
    "<===> options.yml\n:start_version: 3.5\n"
    "<===> inherited/input.scss\na {b: c}\n<===> inherited/output.css\nwrong\n"
    "<===> lower/options.yml\n:start_version: 3.2\n"
    "<===> lower/input.scss\na {b: c}\n<===> lower/output.css\na {\n  b: c;\n}\n"
    "<===> ignored/options.yml\n:ignore_for: [libsass]\n:start_version: 3.2\n"
    "<===> ignored/input.scss\na {b: c}\n<===> ignored/output.css\nwrong\n";
  cli_file(created, root + "/version.hrx", archive);
  std::string out;
  for (int jobs = 1; jobs <= 2; ++jobs) {
    const std::string j = jobs == 1 ? "-j1 " : "-j2 ";
    assert(cli_run("--root=runner-version-fixture --verbose " + j, out) == 0);
    assert(out.find("SKIP version.hrx:inherited") != std::string::npos);
    assert(out.find("SKIP version.hrx:ignored") != std::string::npos);
    assert(out.find("PASS version.hrx:lower") != std::string::npos);
    assert(out.find("cases=3 pass=1 fail=0 skip=2") != std::string::npos);
  }
  assert(hrx_fs::cleanup(created));
}

#ifndef _WIN32
static void writer_sigpipe_is_thread_local()
{
  struct sigaction before, after;
  assert(sigaction(SIGPIPE, NULL, &before) == 0);
  int fds[2];
  assert(pipe(fds) == 0);
  assert(close(fds[0]) == 0);
  bool blocked = false; ssize_t written = 0; int error = 0;
  std::thread writer([&]() {
    blocked = block_writer_sigpipe();
    if (blocked) { written = write(fds[1], "x", 1); error = errno; }
    close(fds[1]);
  });
  writer.join();
  assert(blocked && written == -1 && error == EPIPE);
  assert(sigaction(SIGPIPE, NULL, &after) == 0);
  assert(before.sa_handler == after.sa_handler && before.sa_flags == after.sa_flags);
}
#endif

int main(int argc, char** argv)
{
  if (argc > 1 && std::string(argv[1]) == "--internal-worker") {
    const char* mode = std::getenv("SASS_SPEC_TEST_WORKER");
    if (mode && (std::string(mode) == "timeout-case" || std::string(mode) == "timeout-protocol" ||
        std::string(mode) == "timeout-startup") && file_exists(std::string(mode) + ".marker") == 1)
      return sass_spec_runner_entry(argc, argv);
    return mode && *mode && std::string(mode) != "timing" ? fake_worker(mode) : sass_spec_runner_entry(argc, argv);
  }
  if (argc > 1 && std::string(argv[1]) == "--cli-test") {
    argv[1] = argv[0]; return sass_spec_runner_entry(argc - 1, argv + 1);
  }
  test_executable = absolute_path(argv[0]);
  typedef void (*Suite)();
  const char* names[] = { "subprocess", "diffs", "split", "attached", "failures", "todo", "todo-extra", "conflicts", "missing", "metadata", "version",
    "timeout-case", "timeout-protocol", "timeout-disabled", "timeout-raised", "timeout-startup", "timeout-startup-delay", "timeout-watchdog" };
  const Suite suites[] = { cli_subprocess_output, cli_diagnostic_diffs, cli_split_errors, cli_attached_options, cli_worker_failures, cli_todo_modes,
    cli_todo_overrides, cli_conflicting_expectations, cli_missing_expectations, cli_metadata_values, cli_version_override,
    cli_timeout_case, cli_timeout_protocol, cli_timeout_disabled, cli_timeout_raised, cli_timeout_startup, cli_timeout_startup_delay, cli_timeout_watchdog };
  const size_t count = sizeof(suites) / sizeof(suites[0]);
  if (argc == 3 && std::string(argv[1]) == "--suite-group") {
    for (size_t i = 0; i < count; ++i) if (argv[2] == std::string(names[i])) {
      test_cli_log = std::string("runner-cli-") + names[i] + ".log";
      TEST_BEGIN();
      TEST_CASE(names[i], suites[i]);
      return TEST_END();
    }
    return 2;
  }
  TEST_BEGIN();
#ifndef _WIN32
  // Run before spawning CLI groups so their children cannot inherit the pipe.
  TEST_RUN(writer_sigpipe_is_thread_local());
#endif
  // Separate processes isolate the CLI globals, environment and fixture paths.
  std::vector<std::thread> groups;
  std::vector<int> statuses(count, -1);
  for (size_t i = 0; i < count; ++i)
    assert(file_exists(std::string("runner-group-") + names[i] + ".log") == 0);
  const auto run_group = [&](size_t i) {
    const std::string log = std::string("runner-group-") + names[i] + ".log";
    std::string command = "\"" + test_executable + "\" --suite-group " + names[i] + " > " + log + " 2>&1";
#ifdef _WIN32
    command = "\"" + command + "\"";
#endif
    statuses[i] = std::system(command.c_str());
  };
  size_t deadline_start = 0;
  while (deadline_start < count && std::string(names[deadline_start]).compare(0, 8, "timeout-") != 0) ++deadline_start;
  for (size_t i = 0; i < deadline_start; ++i)
    groups.push_back(std::thread(run_group, i));
  TEST_RUN(escaped_css_mismatch_is_not_hidden());
  TEST_RUN(text_diff_formatting());
  TEST_RUN(text_diff_number_width());
  TEST_RUN(split_error_fixtures());
  TEST_RUN(split_diagnostic_comparisons());
  TEST_RUN(diagnostic_normalization_preserves_escapes());
  TEST_RUN(progress_formatting());
  TEST_RUN(spec_categories());
  TEST_RUN(end_version_is_unsupported());
  TEST_RUN(metadata_yaml_values());
  for (size_t i = 0; i < groups.size(); ++i) groups[i].join();
  for (size_t i = deadline_start; i < count; ++i) run_group(i);
  std::vector<std::string> outputs(count);
  std::vector<bool> read_ok(count), removed(count);
  for (size_t i = 0; i < count; ++i) {
    const std::string log = std::string("runner-group-") + names[i] + ".log";
    read_ok[i] = read_file(log, outputs[i]);
    removed[i] = std::remove(log.c_str()) == 0;
  }
  for (size_t i = 0; i < count; ++i) {
    TEST_CASE(names[i], [&]() {
      assert(read_ok[i]);
      std::cout << outputs[i];
      assert(removed[i]);
      assert(statuses[i] == 0);
    });
  }
  return TEST_END();
}
