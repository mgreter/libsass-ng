/* SPDX-License-Identifier: MIT */
#ifndef SASS_UTILS_TEXT_DIFF_HPP
#define SASS_UTILS_TEXT_DIFF_HPP

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace SassTextDiff {

struct Line {
  size_t start, end, number;
};

inline bool next_line(const std::string& text, size_t& pos, size_t& number, Line& line)
{
  if (pos >= text.size()) return false;
  line.start = pos;
  line.end = text.find('\n', pos);
  if (line.end == std::string::npos) line.end = text.size();
  line.number = ++number;
  pos = line.end == text.size() ? text.size() : line.end + 1;
  return true;
}

inline bool equal_line(const std::string& a, const Line& x, const std::string& b, const Line& y)
{
  const size_t length = x.end - x.start;
  return length == y.end - y.start && a.compare(x.start, length, b, y.start, length) == 0;
}

// Return the length of a well-formed UTF-8 sequence, or zero for an invalid byte.
inline size_t utf8_length(const std::string& s, size_t pos, size_t end)
{
  const unsigned char c = static_cast<unsigned char>(s[pos]);
  size_t n = c >= 0xc2 && c <= 0xdf ? 2 : c >= 0xe0 && c <= 0xef ? 3 : c >= 0xf0 && c <= 0xf4 ? 4 : 0;
  if (!n || n > end - pos) return 0;
  const unsigned char second = static_cast<unsigned char>(s[pos + 1]);
  if (second < 0x80 || second > 0xbf || (c == 0xe0 && second < 0xa0) ||
      (c == 0xed && second > 0x9f) || (c == 0xf0 && second < 0x90) ||
      (c == 0xf4 && second > 0x8f)) return 0;
  for (size_t i = 2; i < n; ++i) {
    const unsigned char byte = static_cast<unsigned char>(s[pos + i]);
    if (byte < 0x80 || byte > 0xbf) return 0;
  }
  return n;
}

// ASCII escapes make column widths deterministic even for wide, combining, or
// malformed Unicode and prevent control bytes from affecting the terminal.
inline std::string cell(const std::string& text, const Line& line, size_t offset, size_t width)
{
  std::string result;
  size_t pos = line.start + offset;
  if (offset) result += '~';
  while (pos < line.end) {
    unsigned char c = static_cast<unsigned char>(text[pos]);
    size_t n = 1;
    std::string piece;
    if (c >= 0x80 && (n = utf8_length(text, pos, line.end)) != 0) {
      unsigned int cp = c & (n == 2 ? 0x1f : n == 3 ? 0x0f : 0x07);
      for (size_t i = 1; i < n; ++i) cp = (cp << 6) | (static_cast<unsigned char>(text[pos + i]) & 0x3f);
      char buf[16]; std::snprintf(buf, sizeof(buf), "\\u{%X}", cp); piece = buf;
    } else if (c == '\\') piece = "\\\\";
    else if (c == '\t') piece = "\\t";
    else if (c >= 0x20 && c < 0x7f && c != '~' && !(c == ' ' && pos + 1 == line.end)) piece.assign(1, static_cast<char>(c));
    else {
      n = 1;
      char buf[5]; std::snprintf(buf, sizeof(buf), "\\x%02X", c); piece = buf;
    }
    if (result.size() + piece.size() > width ||
        (pos + n < line.end && result.size() + piece.size() >= width)) break;
    result += piece; pos += n;
  }
  if (pos < line.end) result += '~';
  result.append(width - result.size(), ' ');
  return result;
}

inline size_t display_width(bool terminal, short columns)
{
  // Leave the last terminal column unused to avoid automatic wrapping.
  return terminal && columns > 0 ? (std::min)(static_cast<size_t>(columns > 1 ? columns - 1 : 1), static_cast<size_t>(160)) : 80;
}

inline size_t digits(size_t value)
{
  size_t count = 1;
  while (value >= 10) { value /= 10; ++count; }
  return count;
}

inline std::string number(const Line* line, size_t width)
{
  if (!line) return std::string(width, ' ');
  size_t value = line->number;
  std::string result(width, ' ');
  for (size_t i = width; i && value; value /= 10) result[--i] = static_cast<char>('0' + value % 10);
  if (!line->number) result[width - 1] = '0';
  return result;
}

struct Table {
  std::string out;
  size_t width, content, number_width;
  bool stacked;
  Table(size_t columns, size_t number_columns) : number_width(number_columns) {
    width = (std::min)((std::max)(columns, (std::max)(static_cast<size_t>(26), number_width + 20)), static_cast<size_t>(160));
    stacked = width < 52 || width < 2 * number_width + 35;
    if (!stacked && width % 2 == 0) --width;
    content = stacked ? width - 9 - number_width : (width - 13 - 2 * number_width) / 2;
    border();
    const std::string blank(number_width, ' ');
    const std::string expected = "expected" + std::string(content - 8, ' ');
    const std::string actual = "actual" + std::string(content - 6, ' ');
    if (stacked) {
      out += "| E " + blank + " | " + expected + " |\n";
      out += "| A " + blank + " | " + actual + " |\n";
    } else {
      out += "| " + blank + " | " + expected + " | " + blank + " | " + actual + " |\n";
    }
    border();
  }
  void border() { out += '+' + std::string(width - 2, '-') + "+\n"; }
  void row(const std::string& expected, const Line* e, const std::string& actual, const Line* a, char mark, size_t offset) {
    const std::string left = e ? cell(expected, *e, offset, content) : std::string(content, ' ');
    const std::string right = a ? cell(actual, *a, offset, content) : std::string(content, ' ');
    const char left_marker = e && (mark == '-' || mark == '!') ? '-' : '|';
    const char right_marker = a && (mark == '+' || mark == '!') ? '+' : '|';
    if (stacked) {
      out += "| E " + number(e, number_width) + " " + left_marker + " " + left + " |\n";
      out += "| A " + number(a, number_width) + " " + right_marker + " " + right + " |\n";
    } else {
      out += "| " + number(e, number_width) + " " + left_marker + " " + left + " | " + number(a, number_width) + " " + right_marker + " " + right + " |\n";
    }
  }
};

struct Row {
  Line expected, actual;
  bool has_expected, has_actual;
  char mark;
  Row(const Line* e, const Line* a, char m) : expected(), actual(), has_expected(e != NULL), has_actual(a != NULL), mark(m) {
    if (e) expected = *e;
    if (a) actual = *a;
  }
};

// Bounded greedy alignment: two preceding context lines, eight-line lookahead,
// and at most 80 rows after the first difference; no quadratic edit matrix.
inline std::string format(const std::string& expected, const std::string& actual, size_t columns = 80)
{
  std::vector<Row> rows;
  rows.reserve(82);
  size_t ep = 0, ap = 0, en = 0, an = 0;
  Line e, a, context[2]; size_t contexts = 0;
  bool has_e = next_line(expected, ep, en, e), has_a = next_line(actual, ap, an, a);
  while (has_e && has_a && equal_line(expected, e, actual, a)) {
    context[contexts % 2] = e; ++contexts;
    has_e = next_line(expected, ep, en, e); has_a = next_line(actual, ap, an, a);
  }
  const size_t kept = (std::min)(contexts, static_cast<size_t>(2));
  for (size_t i = contexts - kept; i < contexts; ++i) rows.push_back(Row(&context[i % 2], &context[i % 2], '|'));
  size_t emitted = 0;
  const size_t max_lines = 80, lookahead = 8;
  while ((has_e || has_a) && emitted < max_lines) {
    if (has_e && has_a && equal_line(expected, e, actual, a)) {
      rows.push_back(Row(&e, &a, '|')); ++emitted;
      has_e = next_line(expected, ep, en, e); has_a = next_line(actual, ap, an, a);
      continue;
    }
    size_t e_skip = 0, a_skip = 0;
    if (has_e && has_a) {
      size_t p = ep, n = en; Line candidate;
      for (size_t i = 1; i <= lookahead && next_line(expected, p, n, candidate); ++i)
        if (equal_line(expected, candidate, actual, a)) { e_skip = i; break; }
      p = ap; n = an;
      for (size_t i = 1; i <= lookahead && next_line(actual, p, n, candidate); ++i)
        if (equal_line(actual, candidate, expected, e)) { a_skip = i; break; }
    }
    if (e_skip && (!a_skip || e_skip <= a_skip)) {
      rows.push_back(Row(&e, NULL, '-')); ++emitted;
      has_e = next_line(expected, ep, en, e);
    } else if (a_skip) {
      rows.push_back(Row(NULL, &a, '+')); ++emitted;
      has_a = next_line(actual, ap, an, a);
    } else {
      rows.push_back(Row(has_e ? &e : NULL, has_a ? &a : NULL, has_e && has_a ? '!' : has_e ? '-' : '+'));
      ++emitted;
      if (has_e) has_e = next_line(expected, ep, en, e);
      if (has_a) has_a = next_line(actual, ap, an, a);
    }
  }
  size_t number_width = 1;
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].has_expected) number_width = (std::max)(number_width, digits(rows[i].expected.number));
    if (rows[i].has_actual) number_width = (std::max)(number_width, digits(rows[i].actual.number));
  }
  Table table(columns, number_width);
  for (size_t i = 0; i < rows.size(); ++i) {
    const Row& row = rows[i];
    const Line* left = row.has_expected ? &row.expected : NULL;
    const Line* right = row.has_actual ? &row.actual : NULL;
    size_t offset = 0;
    if (row.mark == '!' && cell(expected, *left, 0, table.content) == cell(actual, *right, 0, table.content)) {
      const size_t common = (std::min)(left->end - left->start, right->end - right->start);
      while (offset < common && expected[left->start + offset] == actual[right->start + offset]) ++offset;
      while (offset && offset < left->end - left->start && (static_cast<unsigned char>(expected[left->start + offset]) & 0xc0) == 0x80) --offset;
    }
    table.row(expected, left, actual, right, row.mark, offset);
  }
  table.border();
  if (has_e || has_a) table.out += "... [diff truncated]\n";
  return table.out;
}
}
#endif
