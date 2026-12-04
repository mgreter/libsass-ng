/* SPDX-License-Identifier: MIT */
#include <sass.h>
#include "hrx_filesystem.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <vector>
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
               "       hrx-util unpack ARCHIVE NEW_DIRECTORY\n"
               "       hrx-util normalize (--stdout|--check) --scope (layout|specs) ARCHIVE\n";
  return 2;
}


struct NormalizeItem {
  bool file;
  size_t index;
  std::string child;
};
struct NormalizeNode {
  std::map<std::string, NormalizeNode> children;
  std::vector<size_t> files;
  std::vector<NormalizeItem> order;
};
typedef std::vector<size_t> NormalizeGroup;

static int file_rank(const std::string& name)
{
  if (name == "options.yml") return 0;
  if (name == "input.scss" || name == "input.sass") return 1;
  if (name == "output.css") return 4;
  if (name.compare(0, 7, "output-") == 0) return 5;
  if (name == "warning") return 6;
  if (name.compare(0, 7, "warning") == 0) return 7;
  if (name == "error") return 8;
  if (name.compare(0, 5, "error") == 0) return 9;
  return 2;
}

static std::string filename(const char* path)
{
  const char* slash = std::strrchr(path, '/');
  return slash ? slash + 1 : path;
}

static void spec_groups(const NormalizeNode& node, const SassHrx* archive,
                        std::vector<NormalizeGroup>& groups)
{
  std::vector<size_t> files = node.files;
  bool test = false;
  for (size_t i = 0; i < files.size(); ++i) {
    const std::string name = filename(sass_hrx_get_path(archive, files[i]));
    if (name == "input.scss" || name == "input.sass") test = true;
  }
  if (test) {
    std::stable_sort(files.begin(), files.end(), [archive](size_t a, size_t b) {
      return file_rank(filename(sass_hrx_get_path(archive, a))) <
             file_rank(filename(sass_hrx_get_path(archive, b)));
    });
    NormalizeGroup group;
    size_t i = 0;
    while (i < files.size() && file_rank(filename(sass_hrx_get_path(archive, files[i]))) < 2)
      group.push_back(files[i++]);
    while (i < files.size() && file_rank(filename(sass_hrx_get_path(archive, files[i]))) == 2) ++i;
    for (size_t j = 0; j < node.order.size(); ++j) {
      const NormalizeItem& item = node.order[j];
      if (item.file) {
        if (file_rank(filename(sass_hrx_get_path(archive, item.index))) == 2)
          group.push_back(item.index);
      } else {
        std::vector<NormalizeGroup> children;
        spec_groups(node.children.find(item.child)->second, archive, children);
        for (size_t k = 0; k < children.size(); ++k)
          group.insert(group.end(), children[k].begin(), children[k].end());
      }
    }
    group.insert(group.end(), files.begin() + i, files.end());
    if (!group.empty()) groups.push_back(group);
  } else {
    NormalizeGroup direct;
    for (size_t i = 0; i < node.order.size(); ++i) {
      const NormalizeItem& item = node.order[i];
      if (item.file) {
        direct.push_back(item.index);
      } else {
        if (!direct.empty()) { groups.push_back(direct); direct.clear(); }
        spec_groups(node.children.find(item.child)->second, archive, groups);
      }
    }
    if (!direct.empty()) groups.push_back(direct);
  }
}

// The public parser intentionally discards comments. Never discard arbitrary prose.
static bool safe_comments(const std::string& text, bool specs)
{
  if (text.empty()) return true;
  size_t end = text.find('>');
  const std::string boundary = text.substr(0, end + 1);
  size_t pos = 0;
  bool previous_entry = false;
  while (pos < text.size()) {
    size_t header = pos + boundary.size();
    size_t line = text.find('\n', header);
    size_t body = line + 1, next = body;
    while (next < text.size() && text.compare(next, boundary.size(), boundary) != 0) {
      size_t newline = text.find('\n', next);
      if (newline == std::string::npos) { next = text.size(); break; }
      next = newline + 1;
    }
    if (header == line) {
      // Only a complete separator between named entries is unambiguously decorative.
      if (!specs || !previous_entry || next == text.size() ||
          text[next + boundary.size()] != ' ' ||
          text.compare(body, next - body, std::string(80, '=') + "\n") != 0) return false;
      previous_entry = false;
    } else {
      previous_entry = true;
    }
    pos = next;
  }
  return true;
}

static int normalize(const char* path, bool check, bool specs)
{
  std::string bytes;
  if (!read_file(path, bytes)) return 1;
  SassHrx* archive = NULL;
  size_t offset = 0;
  SassHrxStatus status = sass_hrx_parse_copy(bytes.data(), bytes.size(), &archive, &offset);
  if (status != SASS_HRX_OK) return error(status, offset);
  if (sass_hrx_get_warning_count(archive)) {
    for (size_t i = 0; i < sass_hrx_get_warning_count(archive); ++i)
      std::cerr << path << ": cannot normalize duplicate HRX path '"
                << sass_hrx_get_warning_path(archive, i) << "' at byte "
                << sass_hrx_get_warning_offset(archive, i) << "\n";
    sass_hrx_delete(archive); return 1;
  }
  if (!safe_comments(bytes, specs)) {
    std::cerr << path << ": cannot normalize HRX comments without losing information\n";
    sass_hrx_delete(archive); return 1;
  }
  std::vector<NormalizeGroup> groups;
  NormalizeNode root;
  for (size_t i = 0; i < sass_hrx_get_count(archive); ++i) {
    if (!specs) {
      if (groups.empty()) groups.push_back(NormalizeGroup());
      groups[0].push_back(i);
      continue;
    }
    if (sass_hrx_get_is_directory(archive, i)) {
      std::cerr << path << ": specs scope does not support explicit directories\n";
      sass_hrx_delete(archive); return 1;
    }
    std::string name = sass_hrx_get_path(archive, i);
    NormalizeNode* node = &root;
    size_t start = 0, slash;
    while ((slash = name.find('/', start)) != std::string::npos) {
      const std::string child = name.substr(start, slash - start);
      std::pair<std::map<std::string, NormalizeNode>::iterator, bool> inserted =
        node->children.insert(std::make_pair(child, NormalizeNode()));
      if (inserted.second) {
        NormalizeItem item = { false, 0, child };
        node->order.push_back(item);
      }
      node = &inserted.first->second;
      start = slash + 1;
    }
    node->files.push_back(i);
    NormalizeItem item = { true, i, std::string() };
    node->order.push_back(item);
  }
  if (specs) spec_groups(root, archive, groups);
  char* serialized = NULL;
  size_t length = 0;
  status = sass_hrx_serialize(archive, &serialized, &length);
  if (status != SASS_HRX_OK) { sass_hrx_delete(archive); return error(status, 0); }
  std::string boundary;
  if (length) boundary.assign(serialized, std::strchr(serialized, '>') - serialized + 1);
  sass_free_memory(serialized);
  std::string output;
  for (size_t g = 0; g < groups.size(); ++g) {
    if (g) output += boundary + "\n" + std::string(80, '=') + "\n";
    for (size_t j = 0; j < groups[g].size(); ++j) {
      size_t index = groups[g][j];
      output += boundary + " " + sass_hrx_get_path(archive, index);
      bool dir = sass_hrx_get_is_directory(archive, index);
      if (dir) output += '/';
      output += '\n';
      if (!dir) {
        size_t n = 0;
        const char* content = sass_hrx_get_content(archive, index, &n);
        output.append(content, n);
        if ((n || specs) && (j + 1 < groups[g].size() || g + 1 < groups.size())) output += '\n';
      }
    }
  }
  sass_hrx_delete(archive);
  if (check) {
    if (output != bytes) { std::cerr << path << ": not normalized\n"; return 1; }
    return 0;
  }
  if (!write_stdout(output.data(), output.size())) { std::cerr << "failed writing output\n"; return 1; }
  return 0;
}

int main(int argc, char** argv)
{
#ifdef _WIN32
  // All output, including std::cout in list mode, must use exact LF bytes.
  if (_setmode(_fileno(stdout), _O_BINARY) == -1) {
    std::cerr << "cannot configure binary standard output\n";
    return 1;
  }
#endif
  if (argc < 2) return usage();
  if (std::strcmp(argv[1], "normalize") == 0) {
    if (argc != 6 || (std::strcmp(argv[2], "--stdout") != 0 && std::strcmp(argv[2], "--check") != 0) ||
        std::strcmp(argv[3], "--scope") != 0 ||
        (std::strcmp(argv[4], "layout") != 0 && std::strcmp(argv[4], "specs") != 0)) return usage();
    return normalize(argv[5], std::strcmp(argv[2], "--check") == 0, std::strcmp(argv[4], "specs") == 0);
  }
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
