#include "../src/shim/charconv.hpp"
#include "../src/emitter.hpp"
#include "../src/inspect.hpp"
#include "../src/ast_selectors.hpp"
#include "../src/environment_key.hpp"
#include "../src/file.hpp"
#include "../src/string_utils.hpp"
#include "../src/sources.hpp"
#include "../src/exceptions.hpp"

#include <cassert>
#include <cerrno>
#include <cfenv>
#include <limits>
#include <memory>

namespace {

void testBorrowedText()
{
  using namespace Sass;
  const char raw[] = {'a', '\0', 'b', 'X'};
  sass::string_view text(raw, 3);
  assert(StringUtils::startsWith(text, sass::string_view(raw, 2)));
  assert(StringUtils::endsWith(text, sass::string_view(raw + 1, 2)));
  auto parts = StringUtils::split(text, '\0', false);
  assert(parts.size() == 2 && parts[0] == "a" && parts[1] == "b");
  auto trimmed = StringUtils::split(" \talpha , beta, \n", ',', true);
  assert(trimmed.size() == 2 && trimmed[0] == "alpha" && trimmed[1] == "beta");
  auto empty = StringUtils::split("a,,", ',', false);
  assert(empty.size() == 3 && empty[1].empty() && empty[2].empty());
  const sass::string high("\xC3\xA9");
  auto highParts = StringUtils::split(sass::string(" \t") + high + " , " + high + " ", ',', true);
  assert(highParts.size() == 2 && highParts[0] == high && highParts[1] == high);
  assert(!StringUtils::isWhitespaceOnly(high));
  assert(StringUtils::equalsIgnoreCase(high, high));
  assert(!StringUtils::equalsIgnoreCase(high, sass::string("\xC3\x89")));
  assert(toSentence({"one", "two", "three"}, "or", "", "", '\'') == "'one', 'two' or 'three'");
  sass::string trailing = high + " \t";
  StringUtils::makeRightTrimmed(trailing);
  assert(trailing == high);
  trailing = " \t";
  StringUtils::makeRightTrimmed(trailing);
  assert(trailing.empty());

  sass::string name("-webkit-long-pseudo-class-name");
  sass::string_view suffix = StringUtils::unvendorView(name);
  assert(suffix.data() == name.data() + 8);
  assert(suffix == "long-pseudo-class-name");
  assert(StringUtils::unvendorView("--custom") == "--custom");
  assert(StringUtils::startsWith(sass::string_view(), sass::string_view()));
  assert(StringUtils::endsWith(sass::string_view(), sass::string_view()));

  OutputOptions options;
  options.mapopt.mode = SASS_SRCMAP_EMBED_JSON;
  Emitter emitter(options);
  emitter.append_string(text);
  emitter.append_string(sass::string_view());
  emitter.scheduled_space = true;
  emitter.append_string(sass::string("temporary-owned-string"));
  emitter.append_string(sass::string_view("\r\nz!", 3), 2);
  assert(emitter.buffer() == sass::string("a\0b temporary-owned-string\r\nz\r\nz", 32));

  Emitter alias(options);
  alias.append_string(sass::string(200, 'a'));
  alias.scheduled_space = true;
  alias.append_string(sass::string_view(alias.buffer()).substr(1, 150));
  assert(alias.buffer() == sass::string(200, 'a') + " " + sass::string(150, 'a'));
  alias.write_string(sass::string_view(alias.buffer()).substr(0, 100));
  assert(alias.buffer().size() == 451);
  alias.append_string(sass::string_view(alias.buffer()).substr(0, 100), 2);
  assert(alias.buffer().size() == 651);

  Inspect quoted(options);
  quoted.renderQuotedString(text);
  assert(quoted.buffer() == "\"a\\0 b\"");
  Inspect unquoted(options);
  unquoted.renderUnquotedString(sass::string_view("ab\n  cdX", 7));
  assert(unquoted.buffer() == "ab cd");
  Inspect unicodeQuoted(options);
  unicodeQuoted.renderQuotedString(high + "\xEE\x80\x80" "a");
  assert(unicodeQuoted.buffer() == "\"\xC3\xA9\\e000 a\"");
  Inspect unicodeUnquoted(options);
  unicodeUnquoted.renderUnquotedString(high + "\n  " + high);
  assert(unicodeUnquoted.buffer() == high + " " + high);
  Emitter bytes(options);
  bytes.append_char(0xC3);
  bytes.write_char(0xA9);
  assert(bytes.buffer() == high && !bytes.endsWithWhitespace());
}

void testOwnedKeys()
{
  using Sass::EnvKey;
  EnvKey plain(sass::string("long-identifier-that-needs-heap-storage"));
  EnvKey underscored(sass::string("long_identifier_that_needs_heap_storage"));
  assert(plain == underscored && plain.hash() == underscored.hash());
  assert(plain.norm().data() == plain.orig().data());
  assert(underscored.norm().data() != underscored.orig().data());
  EnvKey copied(plain);
  EnvKey moved(std::move(copied));
  plain = EnvKey(sass::string("replacement"));
  assert(moved == underscored && moved.hash() == underscored.hash());
  copied = underscored;
  underscored = EnvKey(sass::string("replacement"));
  assert(copied == moved && copied.hash() == moved.hash());
  copied = EnvKey(sass::string("_private"));
  assert(copied.isPrivate());
  copied = EnvKey();
  assert(copied.empty() && !copied.isPrivate());
}

void testIntegerParsing()
{
  const char raw[] = {'-', '4', '2', 'X'};
  assert(sass::atoi(sass::string_view(raw, 3)) == -42);
  assert(sass::atoi("+00308") == 308);
  assert(sass::atoi("-2147483648") == (std::numeric_limits<int>::min)());
  assert(sass::atoi("2147483647") == (std::numeric_limits<int>::max)());
  for (const char* text : {"", "+", "-", "+-1", "--1", " 1", "1x"}) {
    bool threw = false;
    try { sass::atoi(text); }
    catch (const std::invalid_argument&) { threw = true; }
    assert(threw);
  }
  bool overflow = false;
  try { sass::atoi("2147483648"); }
  catch (const std::out_of_range&) { overflow = true; }
  assert(overflow);
  errno = EDOM;
  std::feclearexcept(FE_ALL_EXCEPT);
  assert(sass::atoi("123") == 123);
  assert(errno == EDOM && std::fetestexcept(FE_ALL_EXCEPT) == 0);
}

void testPathViews()
{
  assert(Sass::File::normalize_import_path(
    sass::string("long-directory-name/other-directory/../file.scss")) ==
    "long-directory-name/file.scss");
  assert(Sass::File::normalize_import_path("../../a/../b/") == "../../b/");
  assert(Sass::File::join_paths("long-directory-name/subfolder/", "../file.scss") ==
    "long-directory-name/file.scss");
  const char root[] = {'/', 'a', '/', 'b', 'X'};
  const char name[] = {'.', '.', '/', 'c', 'X'};
  assert(Sass::File::join_paths(sass::string_view(root, 4), sass::string_view(name, 4)) == "/a/c");
  assert(Sass::File::join_paths(sass::string_view(), sass::string_view()).empty());
  assert(Sass::File::join_paths("/", "../../file.scss") == "/file.scss");
  assert(Sass::File::join_paths("folder", "../../file.scss") == "../file.scss");
  assert(Sass::File::join_paths("../", "../file.scss") == "../../file.scss");
  assert(Sass::File::join_paths("./", "../file.scss") == "./../file.scss");
  assert(Sass::File::join_paths("C:", "../file.scss") == "C:/file.scss");
  assert(Sass::File::join_paths("ignored", "/absolute/file.scss") == "/absolute/file.scss");
  assert(Sass::File::join_paths("ignored", "scheme://host/file.scss") == "scheme://host/file.scss");
  assert(Sass::File::is_absolute_path(sass::string_view(root, 4)));
  assert(!Sass::File::is_absolute_path(sass::string_view(name + 3, 1)));
  assert(!Sass::File::is_absolute_path(sass::string_view()));
  const char scheme[] = {'h', 't', 't', 'p', ':', '/', 'X'};
  assert(!Sass::File::is_absolute_path(sass::string_view(scheme, 5)));
  assert(Sass::File::is_absolute_path(sass::string_view(scheme, 6)));
  assert(Sass::File::make_canonical_path("http://host//\xC3\xA9") == "http://host/\xC3\xA9");
  assert(Sass::File::make_canonical_path("\xC3\xA9//file") == "\xC3\xA9/file");
  assert(!Sass::File::is_absolute_path("\xC3\xA9:/file"));
#ifdef _WIN32
  assert(Sass::File::join_paths("C:\\folder\\sub", "..\\file.scss") == "C:/folder/file.scss");
  assert(Sass::File::join_paths("C:/ignored", "\\\\server\\share") == "//server/share");
#else
  assert(Sass::File::join_paths("folder\\sub", "../file.scss") == "file.scss");
#endif
}

void testAstViews()
{
  using namespace Sass;
  std::unique_ptr<PseudoSelector> copy;
  {
    PseudoSelector original(SourceSpan(), "-vendor-long-pseudo-class-name");
    assert(original.normalized().data() == original.name().data() + 8);
    copy.reset(new PseudoSelector(&original));
    assert(copy->normalized().data() == copy->name().data() + 8);
    original.name(sass::string("-other-different-pseudo-class-name"));
    assert(original.normalized() == "different-pseudo-class-name");
    assert(copy->normalized() == "long-pseudo-class-name");
    assert(copy->normalized().data() == copy->name().data() + 8);
  }
  assert(copy->normalized() == "long-pseudo-class-name");
  copy->name(sass::string("-another-even-longer-pseudo-class-name"));
  assert(copy->normalized() == "even-longer-pseudo-class-name");
}

void testNumberFormatting()
{
  Sass::OutputOptions options;
  options.precision = 0;
  assert(Sass::Inspect::PrintNumber(9999999.5, options) == "10000000");
  options.precision = 2;
  assert(Sass::Inspect::PrintNumber(9999999.9999, options) == "10000000");
  assert(Sass::Inspect::PrintNumber(-9999999.9999, options) == "-10000000");
  assert(Sass::Inspect::PrintNumber(1000000.125, options) == "1000000.13");
  assert(Sass::Inspect::PrintNumber(-1000000.125, options) == "-1000000.13");
}

void testSourcePathSnapshots()
{
  using namespace Sass;
  const sass::string path("relative-directory/long-document-name.scss");
  SourceDataObj descendant;
  {
    SourceStringObj source = SASS_MEMORY_NEW(SourceString, path.c_str(), sass::string("original"));
    source->setSrcIdx(17);
    SourceItplObj child = SASS_MEMORY_NEW(SourceItpl, SourceSpan(source.ptr()), sass::string("child"));
    assert(child->getImpPath() == source->getImpPath());
    assert(child->getAbsPath() == source->getAbsPath());
    assert(child->getSrcIdx() == 17 && child->contentSize() == 5 && child->srcmapsSize() == 0);

    source->resolveAbsPath("/parent-directory/");
    assert(sass::string(child->getAbsPath()) == path);
    const sass::string parentAbs(source->getAbsPath());
    child->resolveAbsPath("/child-directory/");
    assert(sass::string(source->getAbsPath()) == parentAbs);
    assert(sass::string(child->getAbsPath()) != parentAbs);

    descendant = SASS_MEMORY_NEW(SourceItpl, SourceSpan(child.ptr()), sass::string("nested"));
    child->resolveAbsPath("/other-directory/");
  }
  assert(sass::string(descendant->getImpPath()) == path);
  assert(sass::string(descendant->getAbsPath()) == "/child-directory/" + path);
  assert(sass::string(descendant->content()) == "nested");

  SourceStringObj missing = SASS_MEMORY_NEW(SourceString, nullptr, sass::string("original"));
  SourceItplObj emptyChild = SASS_MEMORY_NEW(SourceItpl, SourceSpan(missing.ptr()), sass::string("child"));
  missing->setMissingPaths("parent.scss", "/parent.scss");
  assert(emptyChild->getImpPath() == nullptr && emptyChild->getAbsPath() == nullptr);
  emptyChild->setMissingPaths("child.scss", "/child.scss");
  assert(sass::string(missing->getImpPath()) == "parent.scss");
  assert(sass::string(emptyChild->getImpPath()) == "child.scss");
  emptyChild->setMissingPaths("replacement.scss", "/replacement.scss");
  assert(sass::string(emptyChild->getAbsPath()) == "/child.scss");
}

class ForeignSource : public Sass::SourceData
{
  size_t countLines() override { return 1; }
public:
  sass::string path = "custom-directory/long-custom-source.scss";
  size_t idx = 23;
  size_t getSrcIdx() const override { return idx; }
  void setSrcIdx(size_t value) override { idx = value; }
  const char* getImpPath() const override { return path.c_str(); }
  const char* getAbsPath() const override { return path.c_str(); }
  void resolveAbsPath(const sass::string& pwd) override { path = Sass::File::rel2abs(path, pwd, pwd); }
  sass::string getLine(size_t) override { return "custom"; }
  const char* content() const override { return "custom"; }
  const char* srcmaps() const override { return ""; }
  size_t contentSize() const override { return 6; }
  size_t srcmapsSize() const override { return 0; }
};

class BinaryPathSource : public Sass::SourceWithPath
{
public:
  BinaryPathSource() : SourceWithPath(
    sass::string("prefix\0suffix", 13), sass::string("prefix\0suffix", 13))
  {}
  const char* content() const override { return ""; }
  const char* srcmaps() const override { return ""; }
};

void testForeignSourcePaths()
{
  using namespace Sass;
  SourceDataObj source = SASS_MEMORY_NEW0(ForeignSource);
  const sass::string path(source->getAbsPath());
  SourceItpl child(SourceSpan(source), sass::string("child"));
  source->resolveAbsPath("/other-directory/");
  assert(sass::string(child.getImpPath()) == path);
  assert(sass::string(child.getAbsPath()) == path);
  assert(child.getSrcIdx() == 23);

  SourceDataObj binary = SASS_MEMORY_NEW0(BinaryPathSource);
  SourceItpl bounded(SourceSpan(binary), sass::string("child"));
  bounded.resolveAbsPath("/parent-directory/");
  assert(sass::string(bounded.getAbsPath()) == "/parent-directory/prefix");
}

}

int main()
{
  TEST_BEGIN();
  TEST_RUN(testBorrowedText());
  TEST_RUN(testOwnedKeys());
  TEST_RUN(testIntegerParsing());
  TEST_RUN(testPathViews());
  TEST_RUN(testAstViews());
  TEST_RUN(testNumberFormatting());
  TEST_RUN(testSourcePathSnapshots());
  TEST_RUN(testForeignSourcePaths());
  return TEST_END();
}
