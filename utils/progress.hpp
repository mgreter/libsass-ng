/* SPDX-License-Identifier: MIT */
#ifndef LIBSASS_UTILS_PROGRESS_HPP
#define LIBSASS_UTILS_PROGRESS_HPP
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <string>

namespace SassProgress {
using Clock = std::chrono::steady_clock;

inline std::string elapsed_text(Clock::duration elapsed, int precision)
{
  std::ostringstream text;
  text << std::fixed << std::setprecision(precision)
       << std::chrono::duration<double>(elapsed).count() << "s";
  return text.str();
}

inline size_t progress_width(short columns)
{
  return (std::min)(size_t(79), static_cast<size_t>(columns > 0 ? columns : 80) - 1);
}

inline std::string average_text(Clock::duration elapsed, size_t completed, const char* unit = "spec")
{
  if (!completed) return "avg=n/a";
  std::ostringstream text;
  text << "avg=" << std::fixed << std::setprecision(3)
       << std::chrono::duration<double, std::milli>(elapsed).count() / static_cast<double>(completed)
       << "ms/" << unit;
  return text.str();
}

struct TimingStats {
  size_t count;
  double total_ms, max_ms;
  TimingStats() : count(0), total_ms(0), max_ms(0) {}
  template <typename Rep, typename Period>
  void add(std::chrono::duration<Rep, Period> duration) {
    const double ms = std::chrono::duration<double, std::milli>(duration).count();
    ++count; total_ms += ms; max_ms = (std::max)(max_ms, ms);
  }
  std::string text() const {
    if (!count) return "avg=n/a max=n/a";
    std::ostringstream result;
    result << std::fixed << std::setprecision(3) << "avg=" << total_ms / static_cast<double>(count)
           << "ms/spec max=" << max_ms << "ms";
    return result.str();
  }
};

inline std::string shorten_progress(const std::string& text, size_t width)
{
  std::string safe = text;
  for (size_t i = 0; i < safe.size(); ++i)
    if (static_cast<unsigned char>(safe[i]) < 32 || static_cast<unsigned char>(safe[i]) > 126) safe[i] = '?';
  if (safe.size() <= width) return safe;
  if (width <= 3) return safe.substr(0, width);
  const size_t head = (width - 3) / 3;
  return safe.substr(0, head) + "..." + safe.substr(safe.size() - (width - 3 - head));
}

inline char progress_spinner(Clock::duration elapsed)
{
  const char frames[] = "|/-\\";
  return frames[(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() / 100) % 4];
}

inline std::string progress_line(size_t completed, size_t total, size_t failed,
    const std::string& elapsed, const std::string& current, size_t width, char spinner = '|')
{
  const int count_width = static_cast<int>(std::to_string(total).size());
  std::ostringstream prefix;
  prefix << spinner << " " << std::setw(count_width) << completed << "/" << total
         << "  " << std::setw(7) << elapsed << "  fail=" << std::left << std::setw(count_width) << failed;
  const std::string status = prefix.str();
  if (current.empty() || status.size() + 2 >= width) return shorten_progress(status, width);
  return status + "  " + shorten_progress(current, width - status.size() - 2);
}
}
#endif
