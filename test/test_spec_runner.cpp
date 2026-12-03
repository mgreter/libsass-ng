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

static std::string test_executable;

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

static int cli_run(const std::string& args, std::string& output)
{
  const std::string log = "runner-cli-output.txt";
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

static void cli_subprocess_output()
{
  std::vector<hrx_fs::CreatedPath> created;
  const std::string root = "runner-cli-fixture";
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
  std::string out;
  assert(cli_run("--help", out) == 0 && out.find("usage: sass-spec ") != std::string::npos);
  assert(cli_run("--unknown", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(cli_run("--jobs", out) != 0 && out.find("requires an argument") != std::string::npos);
  assert(cli_run("--jobs=0", out) != 0 && out.find("1 to 256") != std::string::npos);
  const std::string common = "--root=runner-cli-fixture --work-dir=runner-cli-work ";
  assert(cli_run(common + "--jobs=2", out) != 0);
  assert(out.find("FAIL bad: CSS mismatch") != std::string::npos);
  assert(out.find("PASS ") == std::string::npos && normalized_text(out).find('\r') == std::string::npos);
  assert(out.find("cases=3 pass=2 fail=1") != std::string::npos);
  assert(cli_run("-r runner-cli-fixture -w runner-cli-work -j 1 -v -- -dash", out) == 0);
  assert(out.find("PASS -dash") != std::string::npos && normalized_text(out).find('\r') == std::string::npos);
  assert(cli_run(common + "--filter=good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "ood", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run(common + "-f good", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run("-rrunner-cli-fixture -wrunner-cli-work -j24 -fgood", out) == 0);
  assert(out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run("-rrunner-cli-fixture -wrunner-cli-work -vj2 -fgood", out) == 0);
  assert(out.find("PASS good") != std::string::npos);
  assert(cli_run(common + "-vj 2 -fgood", out) == 0 && out.find("PASS good") != std::string::npos);
  assert(cli_run(common + "-j=2 -fgood", out) == 0 && out.find("cases=1 pass=1") != std::string::npos);
  assert(cli_run("-vh", out) == 0 && out.find("usage: sass-spec") != std::string::npos);
  assert(cli_run(common + "-j-1", out) != 0 && out.find("1 to 256") != std::string::npos);
  assert(cli_run(common + "-j0", out) != 0 && out.find("1 to 256") != std::string::npos);
  assert(cli_run(common + "-xj24", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(cli_run(common + "-j --", out) != 0 && out.find("requires an argument") != std::string::npos);
  assert(cli_run(common + "-v -- -dash", out) == 0 && out.find("PASS -dash") != std::string::npos);
  assert(cli_run(common + "--unpack-once", out) != 0 && out.find("unrecognized option") != std::string::npos);
  assert(hrx_fs::cleanup(created));
}

int main(int argc, char** argv)
{
  if (argc > 1 && std::string(argv[1]) == "--internal-worker") return sass_spec_runner_entry(argc, argv);
  if (argc > 1 && std::string(argv[1]) == "--cli-test") { argv[1] = argv[0]; return sass_spec_runner_entry(argc - 1, argv + 1); }
  test_executable = absolute_path(argv[0]);
  TEST_BEGIN();
  TEST_RUN(escaped_css_mismatch_is_not_hidden());
  TEST_RUN(diagnostic_normalization_preserves_escapes());
  TEST_RUN(end_version_is_unsupported());
  TEST_RUN(cli_subprocess_output());
  return TEST_END();
}
