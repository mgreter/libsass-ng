// Compare parsed HRX entries without using filesystem extraction or text I/O.
#include <sass.h>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

static bool load(const char* path, SassHrx** archive)
{
  std::ifstream input(path, std::ios::binary);
  if (!input) return false;
  std::string bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  size_t offset = 0;
  SassHrxStatus status = sass_hrx_parse_copy(bytes.data(), bytes.size(), archive, &offset);
  if (input.bad() || status != SASS_HRX_OK) {
    std::cerr << path << ": " << sass_hrx_get_status_message(status) << " at " << offset << "\n";
    return false;
  }
  return true;
}

int main(int argc, char** argv)
{
  if (argc != 3) return 2;
  SassHrx *a = NULL, *b = NULL;
  if (!load(argv[1], &a) || !load(argv[2], &b)) {
    sass_hrx_delete(a); sass_hrx_delete(b); return 2;
  }
  bool ok = sass_hrx_get_warning_count(a) == 0 && sass_hrx_get_warning_count(b) == 0 &&
            sass_hrx_get_count(a) == sass_hrx_get_count(b);
  for (size_t i = 0; ok && i < sass_hrx_get_count(a); ++i) {
    size_t j = 0;
    while (j < sass_hrx_get_count(b) &&
           std::strcmp(sass_hrx_get_path(a, i), sass_hrx_get_path(b, j))) ++j;
    if (j == sass_hrx_get_count(b) ||
        sass_hrx_get_is_directory(a, i) != sass_hrx_get_is_directory(b, j)) {
      ok = false; break;
    }
    if (!sass_hrx_get_is_directory(a, i)) {
      size_t na = 0, nb = 0;
      const char* ca = sass_hrx_get_content(a, i, &na);
      const char* cb = sass_hrx_get_content(b, j, &nb);
      if (na != nb || std::memcmp(ca, cb, na)) ok = false;
    }
  }
  sass_hrx_delete(a); sass_hrx_delete(b);
  if (!ok) std::cerr << "entry sets or contents differ\n";
  return ok ? 0 : 1;
}
