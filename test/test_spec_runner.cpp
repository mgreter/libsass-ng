#define main sass_spec_runner_entry
#include "../utils/sass_spec.cpp"
#undef main

static SassVfsStatus ADDCALL load_test_string(void* cookie, char** bytes, size_t* length)
{
  const std::string* value = static_cast<const std::string*>(cookie);
  *bytes = static_cast<char*>(sass_alloc_memory(value->empty() ? 1 : value->size()));
  if (!*bytes) return SASS_VFS_OUT_OF_MEMORY;
  std::memcpy(*bytes, value->data(), value->size());
  *length = value->size(); return SASS_VFS_OK;
}
static void escaped_css_mismatch_is_not_hidden()
{
  const std::string root = absolute_path(".");
  std::string input = "a {x: \"a\\\\b\"}\n";
  std::string expected = "a {\n  x: \"a//b\";\n}\n";
  SassVfs* vfs = sass_vfs_create_with_limits(0, 0);
  assert(vfs);
  assert(sass_vfs_register(vfs, (root + "/negative/input.scss").c_str(), &input, load_test_string) == SASS_VFS_OK);
  assert(sass_vfs_register(vfs, (root + "/negative/output.css").c_str(), &expected, load_test_string) == SASS_VFS_OK);
  Archive archive; archive.hrx = NULL; archive.path = "negative"; archive.physical_dir = ".";
  Case test; test.archive = &archive; test.input = "input.scss";
  Result result = run_case(test, root, vfs);
  sass_vfs_delete(vfs);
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
  assert(normalized_diagnostic("differentC:/work/root/a", "C:/work/root", "/spec") == "differentC:/work/root/a");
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
