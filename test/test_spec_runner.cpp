#define main sass_spec_runner_entry
#include "../utils/sass_spec.cpp"
#undef main

static void escaped_css_mismatch_is_not_hidden()
{
  Snapshot snapshot("spec-runner-negative");
  assert(hrx_fs::create_dir(snapshot.root) == 0);
  snapshot.created.push_back(hrx_fs::CreatedPath{snapshot.root, true});
  snapshot.directories.insert(snapshot.root);
  const std::string input = "a {x: \"a\\\\b\"}\n";
  std::string error;
  assert(snapshot.file("input.scss", input.data(), input.size(), error));
  Archive archive;
  archive.hrx = NULL;
  archive.path = snapshot.root;
  archive.physical_dir = ".";
  archive.files["output.css"] = "a {\n  x: \"a//b\";\n}\n";
  Case test;
  test.archive = &archive;
  test.input = "input.scss";
  Result result = run_case(test, ".");
  assert(hrx_fs::cleanup(snapshot.created));
  assert(result.kind == Result::FAIL);
  assert(result.detail.find("CSS mismatch") != std::string::npos);
  assert(result.detail.find("a//b") != std::string::npos);
  assert(result.detail.find("a\\\\b") != std::string::npos);
}

static void diagnostic_normalization_preserves_escapes()
{
  const std::string original = "C:\\work\\root\\input.scss: a\\b\r\nD:\\other\\input.scss\n";
  const std::string expected = "/sass/spec/example\\input.scss: a\\b\nD:\\other\\input.scss";
  assert(normalized_diagnostic(original, "C:/work/root", "/sass/spec/example") == expected);
  assert(normalized_text("a\\b\r\n") != normalized_text("a/b\n"));
  assert(normalized_diagnostic("C:/work/rooted/a", "C:/work/root", "/spec") == "C:/work/rooted/a");
}

static void end_version_is_unsupported()
{
  Options opt;
  std::string error;
  assert(!options(":end_version: 3.2\n", opt, error));
  assert(error == "unsupported option: end_version");
  error.clear();
  assert(options(":start_version: 3.5\n", opt, error));
  assert(opt.skip);
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(escaped_css_mismatch_is_not_hidden());
  TEST_RUN(diagnostic_normalization_preserves_escapes());
  TEST_RUN(end_version_is_unsupported());
  return TEST_END();
}
