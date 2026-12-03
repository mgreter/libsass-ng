#include "../src/source_map.hpp"
#include "../src/sources.hpp"
#include "../src/ast_values.hpp"
#include "../src/terminal.hpp"
#include "../src/file.hpp"
#include "../src/scanner_string.hpp"
#include "../src/logger.hpp"
#include "../src/exceptions.hpp"
#include "../src/string_utils.hpp"
#include "../src/randomize.hpp"

#include <cassert>
#include <iostream>
#include <sstream>
#include <stdexcept>

static void check_terminal_output()
{
  assert(Terminal::count_printable(nullptr) == 0);
  assert(Terminal::count_printable("") == 0);
  assert(Terminal::count_printable("plain") == 5);
  assert(Terminal::count_printable("\x1b[31mred\x1b[0m") == 3);
  assert(Terminal::count_printable("\x1b[1;44mbold\x1b[0m!") == 5);
  std::ostringstream output;
  std::ostringstream errors;
  std::streambuf* old_output = std::cout.rdbuf(output.rdbuf());
  std::streambuf* old_errors = std::cerr.rdbuf(errors.rdbuf());
  Terminal::print(nullptr);
  Terminal::print("plain\n");
  Terminal::print("error\n", true);
  Terminal::print("\x1b[31mred\x1b[0m");
  Terminal::print("\x1b[1;44mbold\x1b[0m", true);
  Terminal::print("\x1b[23567890;123456789m\x1b[32m\x1b[33m\x1b[34m\x1b[35m\x1b[36m\x1b[37m\x1b[41m\x1b[42m\x1b[43m\x1b[45m\x1b[46m\x1b[47m\x1b[0m");
  std::cout.rdbuf(old_output);
  std::cerr.rdbuf(old_errors);
#ifdef _WIN32
  assert(output.str() == "plain\nred");
  assert(errors.str() == "error\nbold");
#else
  assert(output.str().find("plain\n\x1b[31mred") == 0);
  assert(errors.str() == "error\n\x1b[1;44mbold\x1b[0m");
#endif
}

static void check_source_map_offsets()
{
  using namespace Sass;
  SourceDataObj source = SASS_MEMORY_NEW(SourceString, "input.scss", sass::string("abc\ndef"));
  source->setSrcIdx(7);
  Number node(SourceSpan(source, Offset(), Offset::init(0, 3)), 1);
  STD_UNSORTED_STL_MAP<size_t, size_t> remap;
  remap[7] = 0;
  SourceMap map;
  map.reserve(4);
  map.addSourceIndex(7);
  map.addOpenMapping(&node, false);
  assert(map.render(remap) == "AAAA");
  map.prepend(Offset::init(0, 2));
  assert(map.render(remap) == "EAAA");
  map.prepend(Offset::init(1, 0));
  assert(map.render(remap) == ";EAAA");

  SourceMap shifted;
  shifted.moveNextMapping(1, 2);
  shifted.addOpenMapping(&node, false);
  assert(shifted.render(remap) == "EAAC");
  shifted.append(Offset::init(0, 3));
  shifted.moveNextMapping(1, 2);
  shifted.addCloseMapping(&node, false);
  assert(shifted.render(remap) == "EAAC,GAAG");

  SourceMap optional;
  optional.moveNextMapping(1, 1);
  optional.addOpenMapping(&node, true);
  optional.addCloseMapping(&node, true);
  assert(optional.render(remap).empty());
  optional.enableOptionalOpeners(true);
  optional.enableOptionalClosers(true);
  optional.addOpenMapping(&node, true);
  optional.addCloseMapping(&node, true);
  assert(optional.render(remap) == "AAAA,AAAG");

  OutputBuffer prefix(true);
  prefix.buffer = "abc";
  prefix.srcmap->addOpenMapping(&node, false);
  prefix.srcmap->append(Offset(prefix.buffer));
  SourceMap combined;
  combined.addOpenMapping(&node, false);
  combined.prepend(prefix);
  assert(combined.render(remap) == "AAAA,GAAA");
  OutputBuffer moved(std::move(prefix));
  assert(moved.buffer == "abc" && moved.srcmap && !prefix.srcmap);
  SourceMap appended;
  appended.append(moved);
  appended.addOpenMapping(&node, false);
  assert(appended.render(remap) == "GAAA");

  OutputBuffer invalid_column(true);
  invalid_column.srcmap->moveNextMapping(0, 1);
  invalid_column.srcmap->addOpenMapping(&node, false);
  bool threw = false;
  try { combined.prepend(invalid_column); }
  catch (const std::runtime_error& error) {
    threw = sass::string(error.what()) == "prepend sourcemap has illegal column";
  }
  assert(threw);
}

static void check_source_positions()
{
  using namespace Sass;
  const sass::string text("first\r\nsecond\rthird\nfourth");
  SourceDataObj source = SASS_MEMORY_NEW(SourceString, "input.scss", text);
  assert(source->getLine(0) == "first");
  assert(source->getLine(1) == "second");
  assert(source->getLine(2) == "third");
  assert(source->getLine(3) == "fourth");
  assert(source->getLine(4).empty());
  assert(source->contentSize() == text.size());
  assert(source->srcmapsSize() == 0);
  const Offset start = Offset::init(1, 2);
  const Offset end = Offset::init(1, 5);
  assert(Offset::distance(start, end) == Offset::init(0, 3));
  assert(start + Offset::distance(start, end) == end);
  assert(Offset::init(0, 2) * 3 == Offset::init(0, 6));
  assert(Offset::init(1, 2) * 3 == Offset::init(3, 2));
  const SourceSpan span(source, start, Offset::init(0, 3));
  assert(sass::string(span.getFileName()) == "input.scss");
  assert(span.getContent() == source->content());
  assert(span.first(1) == SourceSpan(source, start, Offset::init(0, 1)));
  Number left(span, 1);
  Number right(SourceSpan(source, end, Offset::init(0, 2)), 2);
  assert(SourceSpan::delta(&left, &right) == SourceSpan(source, start, Offset::init(0, 5)));
  SourceSpan unchanged = span;
  assert(source->adjustSourceSpan(unchanged) == span);
  SourceDataObj owned = SASS_MEMORY_NEW(SourceFile, "memory.scss", "memory.scss",
    sass_copy_c_string("body"), sass_copy_c_string("{}"));
  assert(owned->contentSize() == 4 && owned->srcmapsSize() == 2);
  assert(sass::string(owned->srcmaps()) == "{}");
}

static void check_interpolated_sources()
{
  using namespace Sass;
  SourceDataObj source = SASS_MEMORY_NEW(SourceString, "input.scss",
    sass::string("before\nabcXYZdef\nafter"));
  SourceDataObj expanded = SASS_MEMORY_NEW(SourceItpl,
    SourceSpan(source, Offset::init(1, 3), Offset::init(0, 3)),
    sass::string("one\nmid\nthree"));
  assert(expanded->getLine(0) == "before");
  assert(expanded->getLine(1) == "abcone");
  assert(expanded->getLine(2) == "mid");
  assert(expanded->getLine(3) == "threedef");
  assert(expanded->getLine(4) == "after");
  assert(expanded->getLine(5).empty());
  SourceSpan local(expanded, Offset::init(0, 1), Offset::init(0, 2));
  assert(expanded->adjustSourceSpan(local).position == Offset::init(1, 4));

  SourceDataObj multiline = SASS_MEMORY_NEW(SourceString, "input.scss",
    sass::string("before\nabcX\nYdef\nafter"));
  SourceDataObj collapsed = SASS_MEMORY_NEW(SourceItpl,
    SourceSpan(multiline, Offset::init(1, 3), Offset::init(1, 1)), sass::string("Q"));
  assert(collapsed->getLine(1) == "abcQdef");
  assert(collapsed->getLine(2) == "after");
  SourceDataObj inline_text = SASS_MEMORY_NEW(SourceItpl,
    SourceSpan(source, Offset::init(1, 3), Offset::init(0, 3)), sass::string("Q"));
  assert(inline_text->getLine(1) == "abcQdef");
}

static void check_file_search()
{
  using namespace Sass;
  const sass::string cwd = get_pwd();
  const sass::string path = File::rel2abs(__FILE__, cwd, cwd);
  const sass::string directory = File::dir_name(path);
  const sass::string name = File::base_name(path);
  sass::cachemap::str<sass::string, bool> cache;
  StringVector paths;
  paths.push_back(File::join_paths(directory, "missing-runtime-directory"));
  paths.push_back(directory);
  assert(File::find_file("", cwd, paths, cache).empty());
  assert(File::find_file(name, cwd, paths, cache) == path);
  assert(File::find_file("missing-runtime-file", cwd, paths, cache).empty());
  assert(File::find_include(name, cwd, paths, false, cache) == path);
  assert(File::find_include("missing-runtime-file", cwd, paths, true, cache).empty());
#ifdef _WIN32
  assert(File::file_exists("//?/" + path, cwd, cache));
  const sass::string invalid_utf8(1, static_cast<char>(0x80));
  assert(File::get_long_path(invalid_utf8) == invalid_utf8);
#endif
}

static void check_scanner_diagnostics()
{
  using namespace Sass;
  Logger logger;
  SourceDataObj source = SASS_MEMORY_NEW(SourceString, "scanner.scss",
    sass::string("abc\rnext\nlast"));
  StringScanner scanner(logger, source);
  assert(scanner.hasLineBreak(source->content()));
  assert(scanner.hasLineBreak(source->content() + 4));
  assert(!scanner.hasLineBreak(source->content() + 9));
  const char* messages[] = { "expected letter x.", "expected xyz.",
    "expected token.", "expected no more input.", "bad scanner" };
  for (size_t i = 0; i < 5; ++i) {
    bool threw = false;
    try {
      switch (i) {
      case 0: scanner.expectChar('x', "letter x"); break;
      case 1: scanner.expect("xyz"); break;
      case 2: scanner.expect("xyz", "token"); break;
      case 3: scanner.expectDone(); break;
      case 4: scanner.error("bad scanner", BackTraces(), scanner.rawSpan()); break;
      }
    } catch (const Exception::ParserException& error) {
      threw = sass::string(error.what()) == messages[i];
    }
    assert(threw);
    assert(scanner.position == source->content());
  }
  assert(scanner.scan("abc\rnext\nlast"));
  scanner.expectDone();
}

static void check_string_and_random_helpers()
{
  using namespace Sass;
  assert(StringUtils::endsWith("prefix-tail", "tail", 4));
  assert(!StringUtils::endsWith("prefix-tail", "TAIL", 4));
  assert(!StringUtils::endsWith("x", "tail", 4));
  assert(StringUtils::endsWith("x", "", 0));
  sass::string text("a--b--c");
  StringUtils::replaceAll(text, "--", ":");
  assert(text == "a:b:c");
  const sass::vector<sass::string> empty;
  assert(StringUtils::join(empty, ":").empty());
  sass::vector<sass::string> items = { "one", "two" };
  assert(StringUtils::join(items, ":") == "one:two");
  items.resize(1);
  assert(StringUtils::join(items, ":") == "one");
  for (size_t i = 0; i < 32; ++i) {
    const float value = getRandomFloat(-2.0f, 5.0f);
    assert(value >= -2.0f && value <= 5.0f);
  }
}

int main()
{
  TEST_BEGIN();
  TEST_RUN(check_terminal_output());
  TEST_RUN(check_source_map_offsets());
  TEST_RUN(check_source_positions());
  TEST_RUN(check_interpolated_sources());
  TEST_RUN(check_file_search());
  TEST_RUN(check_scanner_diagnostics());
  TEST_RUN(check_string_and_random_helpers());
  return TEST_END();
}
