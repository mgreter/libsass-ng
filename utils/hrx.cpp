/* SPDX-License-Identifier: MIT */
#include <sass.h>
#include "hrx_filesystem.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static bool read_file(const char* path, std::string& data)
{
  std::ifstream input(path, std::ios::binary);
  if (!input) { std::cerr << "cannot open " << path << "\n"; return false; }
  data.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  if (input.bad()) { std::cerr << "cannot read " << path << "\n"; return false; }
  return true;
}

static bool write_stdout(const char* data, size_t length)
{
  if (length && std::fwrite(data, 1, length, stdout) != length) return false;
  return std::fflush(stdout) == 0;
}

static int error(enum SassHrxStatus status, size_t offset)
{
  std::cerr << "HRX: " << sass_hrx_get_status_message(status) << " at byte " << offset << "\n";
  return 1;
}

static int usage()
{
  std::cerr << "usage: hrx-util pack [PATH SOURCE ...] > archive.hrx\n"
               "       hrx-util list ARCHIVE\n"
               "       hrx-util cat ARCHIVE PATH > file\n"
               "       hrx-util unpack ARCHIVE NEW_DIRECTORY\n";
  return 2;
}

int main(int argc, char** argv)
{
#ifdef _WIN32
  // Pack and cat must write exact bytes without Windows newline translation.
  if (_setmode(_fileno(stdout), _O_BINARY) == -1) {
    std::cerr << "cannot configure binary standard output\n";
    return 1;
  }
#endif
  if (argc < 2) return usage();
  struct SassHrx* archive = NULL;
  size_t offset = 0;
  enum SassHrxStatus status = SASS_HRX_OK;
  if (std::strcmp(argv[1], "pack") == 0) {
    if ((argc - 2) % 2 != 0) return usage();
    status = sass_hrx_parse_copy(NULL, 0, &archive, NULL);
    if (status != SASS_HRX_OK) return error(status, 0);
    for (int i = 2; i < argc; i += 2) {
      std::string content;
      if (!read_file(argv[i + 1], content)) { sass_hrx_delete(archive); return 1; }
      status = sass_hrx_add_copy(archive, argv[i], false, content.data(), content.size());
      if (status != SASS_HRX_OK) { sass_hrx_delete(archive); return error(status, 0); }
    }
    char* result = NULL;
    size_t length = 0;
    status = sass_hrx_serialize(archive, &result, &length);
    sass_hrx_delete(archive);
    if (status != SASS_HRX_OK) return error(status, 0);
    bool ok = write_stdout(result, length);
    sass_free_memory(result);
    if (!ok) { std::cerr << "failed writing output\n"; return 1; }
    return 0;
  }
  const bool list = std::strcmp(argv[1], "list") == 0 && argc == 3;
  const bool cat = std::strcmp(argv[1], "cat") == 0 && argc == 4;
  const bool unpack = std::strcmp(argv[1], "unpack") == 0 && argc == 4;
  if (!list && !cat && !unpack) return usage();
  std::string bytes;
  if (!read_file(argv[2], bytes)) return 1;
  status = sass_hrx_parse_copy(bytes.data(), bytes.size(), &archive, &offset);
  if (status != SASS_HRX_OK) return error(status, offset);
  for (size_t i = 0; i < sass_hrx_get_warning_count(archive); ++i)
    std::cerr << argv[2] << ": duplicate HRX path '" << sass_hrx_get_warning_path(archive, i)
              << "' at byte " << sass_hrx_get_warning_offset(archive, i) << "; last entry wins\n";
  if (unpack) {
    std::string message;
    bool ok = hrx_fs::unpack(archive, argv[3], message);
    sass_hrx_delete(archive);
    if (!ok) std::cerr << message << "\n";
    return ok ? 0 : 1;
  }
  bool found = false;
  for (size_t i = 0; i < sass_hrx_get_count(archive); ++i) {
    const char* path = sass_hrx_get_path(archive, i);
    if (list) {
      std::cout << path << (sass_hrx_get_is_directory(archive, i) ? "/\n" : "\n");
    } else if (std::strcmp(path, argv[3]) == 0 && !sass_hrx_get_is_directory(archive, i)) {
      size_t length = 0;
      const char* content = sass_hrx_get_content(archive, i, &length);
      found = write_stdout(content, length);
      break;
    }
  }
  sass_hrx_delete(archive);
  if (!list && !found) { std::cerr << "entry not found or output failed\n"; return 1; }
  if (list && !std::cout) { std::cerr << "failed writing output\n"; return 1; }
  return 0;
}
