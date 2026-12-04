/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "capi_getopt.hpp"

#include <cstring>
#include <iomanip>
#include "exceptions.hpp"
#include "string_utils.hpp"
#include "capi_compiler.hpp"
#include "capi_guard.hpp"
#include <memory>
#include <new>

using namespace Sass;

/////////////////////////////////////////////////////////////////////////
// This file implements something very similar to GNU (long) getopt.
// It supports parsing a list of string arguments to configure a compiler.
// Corresponds exactly to how SassC will parse `argv` command line
// arguments and makes this feature available to all implementors.
/////////////////////////////////////////////////////////////////////////
// So far we support boolean, string and enumeration options and we
// might extend this list if the need arises. Boolean options don't
// allow any argument, but can be inverted with the `--no-` prefix.
// Other options may have an additional argument and also a default.
/////////////////////////////////////////////////////////////////////////
// Some of the key features and short-comings are:
// - Support for boolean options with [--no-] prefix
// - Short options don't support exclamation `!` mark yet
// - Supports name shortening, if target can be identified uniquely
/////////////////////////////////////////////////////////////////////////
// You may also use this API to completely use different or additional
// options. Although part of LibSass, it could also be used standalone.
// APIs are quite raw and not optimized for multi purpose though.
/////////////////////////////////////////////////////////////////////////


// Single enumeration item for sass options
// Maps an option to the given enum integer.
struct SassGetOptEnum
{
public:
  int enumid;
  const char* string;
  SassGetOptEnum(const char* name, int id) :
    enumid(id),
    string(name)
  {}
};

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

class SassOption {
public:
  const char shrt = '\0';
  const char* name;
  const char* desc;
  const bool boolean = false;
  const char* argument = nullptr;
  const bool optional = false;
  // Used if an optional argument is omitted
  const char* defval = nullptr;
  const struct SassGetOptEnum* enums;
  void (*cb) (struct SassGetOpt* getopt, union SassOptionValue value);
  SassOption(
    const char shrt = '\0',
    const char* name = nullptr,
    const char* desc = nullptr,
    const bool boolean = false,
    const char* argument = nullptr,
    const bool optional = false,
    const char* defval = nullptr,
    const struct SassGetOptEnum* enums = nullptr,
    void (*cb) (struct SassGetOpt* getopt, union SassOptionValue value) = nullptr
  ) :
    shrt(shrt),
    name(name),
    desc(desc),
    boolean(boolean),
    argument(argument),
    optional(optional),
    defval(defval),
    enums(enums),
    cb(cb)
  {}
  SassOption(const SassOption&) = default;
  SassOption(SassOption&&) = default;
  // Option definitions contain immutable flags and cannot be replaced in place.
  SassOption& operator=(const SassOption&) = delete;
  SassOption& operator=(SassOption&&) = delete;
};

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

struct SassArgument {
  bool optional = false;
  const char* name;
  void (*cb) (struct SassGetOpt* getopt, const char* arg);
  SassArgument(
    bool optional = false,
    const char* name = nullptr,
    void (*cb) (struct SassGetOpt* getopt, const char* arg) = nullptr
  ) :
    optional(optional),
    name(name),
    cb(cb)
  {}
};

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

struct SassGetOpt {
  Compiler& compiler;
  sass::string wasAssignment;
  bool needsArgumentWasShort = false;
  const SassOption* lastArg = nullptr;
  const SassOption* needsArgument = nullptr;
  sass::vector<sass::string> args = {};
  sass::vector<SassOption> options;
  sass::vector<struct SassArgument> arguments;
  SassGetOpt(Compiler& compiler) :
    compiler(compiler)
  {}
  SassGetOpt(const SassGetOpt&) = default;
  SassGetOpt(SassGetOpt&&) = default;
  // A parser remains bound to its original compiler for its lifetime.
  SassGetOpt& operator=(const SassGetOpt&) = delete;
  SassGetOpt& operator=(SassGetOpt&&) = delete;
};

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

// Enums for input format option
const struct SassGetOptEnum format_options[] = {
  { "scss", SASS_IMPORT_SCSS },
  { "sass", SASS_IMPORT_SASS },
  { "css", SASS_IMPORT_CSS },
  { "auto", SASS_IMPORT_AUTO },
  { nullptr, 0 }
};

// Enums for output style option
const struct SassGetOptEnum style_options[] = {
  { "nested", SASS_STYLE_NESTED },
  { "expanded", SASS_STYLE_EXPANDED },
  { "compact", SASS_STYLE_COMPACT },
  { "compressed", SASS_STYLE_COMPRESSED },
  { nullptr, 0 }
};

// Enums for source-map mode option
const struct SassGetOptEnum srcmap_options[] = {
  { "none", SASS_SRCMAP_NONE },
  { "create", SASS_SRCMAP_CREATE },
  { "link", SASS_SRCMAP_EMBED_LINK },
  { "embed", SASS_SRCMAP_EMBED_JSON },
  { nullptr, 0 }
};

// Simple proxy functions to call out to compiler (or set certain options directly)
static void getopt_set_input_format(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.input_syntax = value.syntax; }
static void getopt_set_output_style(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.output_style = value.style; }
static void getopt_add_include_path(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.addIncludePaths(value.string); }
static void getopt_load_plugins(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.loadPlugins(value.string); }
static void getopt_set_srcmap_mode(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.mapopt.mode = value.mode; }
static void getopt_set_srcmap_file_urls(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.mapopt.file_urls = value.boolean; }
static void getopt_set_srcmap_contents(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.mapopt.embed_contents = value.boolean; }
//static void getopt_set_srcmap_root(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.mapopt.root = value.boolean; }
static void getopt_set_srcmap_path(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.mapopt.path = value.string ? value.string : ""; }
static void getopt_set_term_unicode(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.support_unicode = value.boolean; }
static void getopt_set_term_colors(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.support_colors = value.boolean; }
static void getopt_set_suppress_stderr(struct SassGetOpt* getopt, union SassOptionValue value) { getopt->compiler.suppress_stderr = true; }

static void getopt_error(struct SassGetOpt* getopt, const char* what)
{
  if (getopt) {
    handle_error(getopt->compiler, 9, what, nullptr);
  }
}

// Report an unexpected exception on the compiler (same status codes as
// the compiler's own error handler), so the caller sees it as a regular
// error. Falls back to stderr if even that fails (e.g. out of memory).
static void getopt_report(Compiler& compiler, int status, const char* what) noexcept
{
  try { handle_error(compiler, status, what, nullptr); }
  catch (...) { reportCapiException("getopt", what); }
}

// Exception barrier for the getopt C-API functions. Option callbacks
// and allocations may throw, which must never cross the C boundary.
template <typename F>
static void getopt_guard(Compiler& compiler, F&& body) noexcept
{
  try { body(); }
  catch (const std::bad_alloc& e) { getopt_report(compiler, 2, e.what()); }
  catch (const std::exception& e) { getopt_report(compiler, 3, e.what()); }
  catch (...) { getopt_report(compiler, 5, "unknown"); }
}

// Precision setter has specific validation (no corresponding type in GetOpt parser)
static void getopt_set_precision(struct SassGetOpt* getopt, union SassOptionValue value)
{
  // The GetOpt API does not yet know integers
  try {
    // Try to convert the precision string to int
    getopt->compiler.setPrecision(std::stoi(value.string));
  }
  catch (std::exception&) {
    getopt_error(getopt, "option '--precision' is not a valid integer");
    return; // return after error
  }
}

static void cli_sass_compiler_set_line_numbers(struct SassGetOpt* getopt, union SassOptionValue value) {
  // Emit `/* line N, file */` comments before each rule
  getopt->compiler.source_comments = value.boolean;
}


static void getopt_print_help(struct SassGetOpt* getopt, std::ostream& stream);

// static void cli_sass_compiler_version(struct SassGetOpt* getopt, union SassOptionValue value) {
//   getopt_print_help(getopt, std::cerr);
//   exit(0);
// }

//static void cli_sass_compiler_help(struct SassGetOpt* getopt, union SassOptionValue value) {
//  getopt_print_help(getopt, std::cerr);
//  exit(0);
//}

static void cli_sass_compiler_input_file_arg(struct SassGetOpt* getopt, const char* path)
{
  // A lone `--` means read from stdin (see `INPUT_FILE|--`)
  if (strcmp(path, "--") == 0) {
    getopt->compiler.read_policy_started = true;
    if (getopt->compiler.no_filesystem)
      throw std::runtime_error("stdin denied by compiler no-filesystem policy");
  }
  struct SassImport* entry = strcmp(path, "--") == 0
    ? sass_make_stdin_import("stream://stdin")
    : sass_make_file_import(path);
  sass_compiler_set_entry_point(getopt->compiler.wrap(), entry);
  sass_delete_import(entry);
}

static void cli_sass_compiler_output_file_arg(struct SassGetOpt* getopt, const char* path)
{
  sass_compiler_set_output_path(getopt->compiler.wrap(), path);
}


static sass::string format_option(struct SassGetOpt* getopt, SassOption& option)
{
  Compiler& compiler(getopt->compiler);
  sass::sstream line;
  if (option.shrt) {
    line << compiler.getTerm(Terminal::bold_magenta);
    line << "-" << option.shrt;
    line << compiler.getTerm(Terminal::reset);
    if (option.name) line << ", ";
  }
  else {
    line << "    ";
  }
  if (option.name) {
    line << compiler.getTerm(Terminal::green);
    line << "--";
    line << compiler.getTerm(Terminal::reset);
    if (option.boolean) {
      line << compiler.getTerm(Terminal::blue);
      line << "[no-]";
      line << compiler.getTerm(Terminal::reset);
    }
    line << compiler.getTerm(Terminal::green);
    line << option.name;
    line << compiler.getTerm(Terminal::reset);
  }
  if (option.argument) {
    if (option.optional) line << "[";
    line << "=";
    line << compiler.getTerm(Terminal::cyan);
    line << option.argument;
    line << compiler.getTerm(Terminal::reset);
    if (option.optional) line << "]";
  }
  return line.str();
}

void getopt_print_help(struct SassGetOpt* getopt, std::ostream& stream)
{
  size_t longest = 20;
  // Determine longest option to align them all
  for (SassOption& option : getopt->options) {
    sass::string fmt(format_option(getopt, option));
    size_t len = Terminal::count_printable(fmt.c_str()) + 2;
    if (len > longest) longest = len;
  }
  // Print out each option line by line
  for (SassOption& option : getopt->options) {
    sass::string fmt(format_option(getopt, option));
    size_t len = Terminal::count_printable(fmt.c_str());
    stream << "  " << fmt;
    stream << sass::string(longest - len, stream.fill())
      << sass::string(2, stream.fill()) << option.desc;
    stream << "\n";
    if (option.enums) {
      auto enums = option.enums;
      sass::vector<sass::string> names;
      while (enums && enums->string) {
        names.push_back(enums->string);
        enums += 1;
      }
      stream << sass::string(longest, stream.fill()) << sass::string(4, stream.fill());
      if (option.argument) {
        stream << getopt->compiler.getTerm(Terminal::cyan);
        stream << option.argument;
        stream << getopt->compiler.getTerm(Terminal::reset);
        stream << " must be ";
      }
      stream << toSentence(names, "or",
        getopt->compiler.getTerm(Terminal::yellow),
        getopt->compiler.getTerm(Terminal::reset),
      '\'');
      // Value used if the optional argument is omitted
      if (option.optional && option.defval) {
        stream << " (default ";
        stream << getopt->compiler.getTerm(Terminal::yellow);
        stream << "'" << option.defval << "'";
        stream << getopt->compiler.getTerm(Terminal::reset);
        stream << ")";
      }
      stream << "\n";
    }
  }
}

static sass::vector<const SassOption*> find_short_options(struct SassGetOpt* getopt, const char arg)
{
  sass::vector<const SassOption*> matches;
  for (SassOption& option : getopt->options) {
    if (option.shrt == arg) {
      matches.push_back(&option);
    }
  }
  return matches;
}

static sass::vector<const SassOption*> find_long_options(struct SassGetOpt* getopt, const sass::string& arg)
{
  sass::vector<const SassOption*> matches;
  for (const SassOption& option : getopt->options) {
    // Options may be registered with only a short name
    if (option.name == nullptr) continue;
    if (StringUtils::startsWithIgnoreCase(option.name, arg)) {
      if (arg == option.name) return { &option };
      matches.push_back(&option);
    }
    if (option.boolean) {
      if (StringUtils::startsWithIgnoreCase(arg, "no-", 3)) {
        sass::string name(arg.begin() + 3, arg.end());
        if (StringUtils::startsWithIgnoreCase(option.name, name)) {
          // Compare the name without `no-` for an exact match
          if (name == option.name) return { &option };
          matches.push_back(&option);
        }
      }
    }
  }
  return matches;
}

static sass::vector<const struct SassGetOptEnum*> find_options_enum(
  const struct SassGetOptEnum* enums, const sass::string& arg)
{
  sass::vector<const struct SassGetOptEnum*> matches;
  while (enums && enums->string) {
    if (StringUtils::startsWithIgnoreCase(enums->string, arg)) {
      matches.push_back(enums);
    }
    enums += 1;
  }
  return matches;
}

// Check for too many or not enough arguments
// Skip this check if nothing is expected at all
// This will simply store the arguments in `args`
static void getopt_check_and_consume_arguments(struct SassGetOpt* getopt)
{
  if (getopt->compiler.state) return;
  if (getopt->arguments.empty()) return;
  size_t want_size = getopt->arguments.size();
  size_t requiring = getopt->arguments.size();
  for (const auto& arg : getopt->arguments) {
    if (arg.optional) requiring -= 1;
  }
  size_t have_size = getopt->args.size();
  size_t check_size = have_size > requiring ? have_size : requiring;
  for (size_t i = 0; i < check_size; i += 1) {
    if (i >= have_size) {
      sass::sstream strm;
      sass::string value(getopt->arguments[i].name);
      StringUtils::replaceAll(value, "'", "\\'");
      strm << "missing required argument '" << value << "'";
      sass::string msg(strm.str());
      getopt_error(getopt, msg.c_str());
      return; // return after error
    }
    if (want_size <= i) {
      sass::sstream strm;
      sass::string value(getopt->args[i]);
      StringUtils::replaceAll(value, "'", "\\'");
      strm << "extra argument '" << value << "'";
      sass::string msg(strm.str());
      getopt_error(getopt, msg.c_str());
      return; // return after error
    }
    // Call back to registered handler
    getopt->arguments[i].cb(getopt, getopt->args[i].c_str());
  }
}

// Find the enum with the exact name (case-insensitive)
static const struct SassGetOptEnum* find_option_enum(
  const struct SassGetOptEnum* enums, const char* name)
{
  while (name && enums && enums->string) {
    if (StringUtils::equalsIgnoreCase(enums->string, sass::string(name))) {
      return enums;
    }
    enums += 1;
  }
  return nullptr;
}

// Invoke the pending option with its default value, since
// its optional argument was omitted (a zeroed value if the
// option has no default, e.g. enum id 0 or a NULL string).
static void getopt_apply_default(struct SassGetOpt* getopt)
{
  const SassOption* option = getopt->needsArgument;
  getopt->needsArgumentWasShort = false;
  getopt->needsArgument = nullptr;
  union SassOptionValue result {};
  if (option->enums) {
    // Validated when registering the option
    if (auto match = find_option_enum(option->enums, option->defval)) {
      result.integer = match->enumid;
    }
  }
  else {
    result.string = option->defval;
  }
  option->cb(getopt, result);
}

// Check for pending required option
static void getopt_check_required_option(struct SassGetOpt* getopt)
{
  if (getopt->compiler.state) return;
  // Optional argument was omitted
  if (getopt->needsArgument && getopt->needsArgument->optional) {
    getopt_apply_default(getopt);
    return;
  }
  // Expected argument, error
  if (getopt->needsArgument) {
    sass::sstream strm;
    if (getopt->needsArgumentWasShort) {
      sass::string value(1, getopt->needsArgument->shrt);
      // StringUtils::makeReplace(value, "'", "\\'"); // only a char
      strm << "option '-" << value << "' requires an argument'";
    }
    else {
      sass::string value(getopt->needsArgument->name);
      StringUtils::replaceAll(value, "'", "\\'");
      strm << "option '--" << value << "' requires an argument'";
    }
    sass::string msg(strm.str());
    getopt_error(getopt, msg.c_str());
    return; // return after error
  }
}

// Function that must be consecutively called for every argument.
// Ensures to properly handle cases where a mandatory or optional
// argument, if required by the previous option, is handled correctly.
// This is a bit different to "official" GNU GetOpt, but should be
// reasonably well and support more advanced usages than before.
static void getopt_parse(struct SassGetOpt* getopt, const char* value)
{
  if (value == nullptr) return;
  if (getopt->compiler.state) return;
  sass::string arg(value);
  StringUtils::makeTrimmed(arg);
  union SassOptionValue result {};

  if (arg != "-" && arg != "--" &&
    arg[0] == '-' && getopt->wasAssignment.empty())
  {
    getopt_check_required_option(getopt);
    sass::vector<const SassOption*> opts;

    // Preserve valid legacy clusters where optional arguments defaulted between
    // short options; otherwise the first argument-taking option consumes the suffix.
    if (arg[1] != '-' && arg.size() > 2) {
      for (size_t i = 1; i < arg.size(); ++i) {
        auto matches = find_short_options(getopt, arg[i]);
        if (matches.size() != 1) break;
        const SassOption* option = matches[0];
        if (!option->argument) continue;
        if (i + 1 == arg.size()) {
          if (option->optional) break;
          for (size_t j = 1; j <= i; ++j) {
            sass::string short_option("-"); short_option += arg[j];
            getopt_parse(getopt, short_option.c_str());
            if (getopt->compiler.state) return;
          }
          return;
        }
        bool old_cluster = option->optional;
        for (size_t j = i + 1; old_cluster && j < arg.size(); ++j) {
          auto suffix = find_short_options(getopt, arg[j]);
          if (suffix.size() > 1) break;
          if (suffix.empty() || (suffix[0]->argument && !suffix[0]->optional))
            old_cluster = false;
        }
        if (old_cluster) break;
        for (size_t j = 1; j <= i; ++j) {
          sass::string short_option("-"); short_option += arg[j];
          getopt_parse(getopt, short_option.c_str());
          if (getopt->compiler.state) return;
        }
        sass::string short_option("-"); short_option += arg[i];
        // Accept -x=value; keep any further '=' characters in the value.
        size_t start = i + 1;
        if (arg[start] == '=') ++start;
        sass::string attached = arg.substr(start);
        getopt->wasAssignment = short_option;
        getopt_parse(getopt, attached.c_str());
        getopt->wasAssignment.clear();
        return;
      }
    }

    // Check if we have some assignment
    size_t assign = arg.find_first_of('=');
    if (assign != std::string::npos) {
      sass::string key = arg.substr(0, assign);
      sass::string val = arg.substr(assign + 1);
      getopt_parse(getopt, key.c_str());
      getopt->wasAssignment = key;
      getopt_parse(getopt, val.c_str());
      getopt->wasAssignment.clear();
      return;
    }

    // Long argument
    if (arg[1] == '-') {
      arg.erase(0, 2);
      opts = find_long_options(getopt, arg);
      getopt_check_required_option(getopt);
    }
    // Short argument
    else {
      arg.erase(0, 1);
      // Split multiple short args
      if (arg.size() > 1) {
        for (size_t i = 0; i < arg.size(); i += 1) {
          sass::string split("-"); split += arg[i];
          sass_getopt_parse(getopt, split.c_str());
          getopt_check_required_option(getopt);
          // break on first error
        }
        return;
      }
      opts = find_short_options(getopt, arg[0]);
      // Consume further until has arg
    }
    if (opts.size() == 0) {
      sass::sstream strm;
      strm << "unrecognized option '--" << arg << "'";
      sass::string msg(strm.str());
      getopt_error(getopt, msg.c_str());
      return; // return after error
    }
    if (opts.size() > 1) {
      sass::sstream strm;
      if (value[0] == '-' && value[1] == '-') {
        strm << "option '--" << arg << "' is ambiguous; possibilities: ";
        for (auto opt : opts) strm << "'--" << opt->name << "'" << std::setw(4);
      }
      else {
        // Should never happen if you configured your options right
        // Triggered by sassc.exe -MP
        strm << "option '-" << arg << "' is ambiguous1 (internal error)";
        for (auto opt : opts) strm << "'--" << opt->name << "'" << std::setw(4);
      }
      sass::string msg(strm.str());
      getopt_error(getopt, msg.c_str());
      return; // return after error
    }
    getopt->lastArg = opts[0];
    getopt->needsArgument = opts[0]->argument ? opts[0] : nullptr;
    getopt->needsArgumentWasShort = value[0] == '-' && value[1] != '-';

    // Check boolean options right away
    if (opts[0]->boolean) {
      // Get boolean result (invert if argument has "no-" prefix)
      result.boolean = !StringUtils::startsWithIgnoreCase(arg, "no-", 3);
    }
    if (!getopt->needsArgument) {
      opts[0]->cb(getopt, result);
    }
  }
  else if (getopt->needsArgument) {
    if (getopt->needsArgument->enums) {
      auto matches = find_options_enum(
        getopt->needsArgument->enums, arg);
      // An optional argument only consumes a separate value if it is
      // valid, otherwise it was omitted and this is a regular argument
      if (matches.size() == 0 && getopt->needsArgument->optional
        && getopt->wasAssignment.empty())
      {
        getopt_apply_default(getopt);
        if (getopt->compiler.state) return;
        getopt->args.push_back(arg);
        return;
      }
      if (matches.size() == 0) {
        sass::sstream strm;
        strm << "enum '" << arg << "' is not valid for option '";
        if (getopt->needsArgumentWasShort) {
          strm << "-" << getopt->needsArgument->shrt;
        }
        else {
          strm << "--" << getopt->needsArgument->name;
        }
        strm << "' (valid enums are ";
        auto enums = getopt->needsArgument->enums;
        sass::vector<sass::string> names;
        while (enums && enums->string) {
          names.push_back(enums->string);
          enums += 1;
        }
        strm << Sass::toSentence(names, "or",
          getopt->compiler.getTerm(Terminal::yellow),
          getopt->compiler.getTerm(Terminal::reset), '\'') << ")";
        sass::string msg(strm.str());
        getopt_error(getopt, msg.c_str());
        return; // return after error
      }
      else if (matches.size() > 1) {

        sass::sstream strm;
        strm << "enum '" << arg << "' for option '";
        if (getopt->needsArgumentWasShort) {
          strm << "-" << getopt->needsArgument->shrt;
        }
        else {
          strm << "--" << getopt->needsArgument->name;
        }
        strm << "' is ambiguous (possibilities are ";
        sass::vector<sass::string> names;
        for (auto match : matches) {
          names.push_back(match->string);
        }
        strm << toSentence(names, "or",
          getopt->compiler.getTerm(Terminal::yellow),
          getopt->compiler.getTerm(Terminal::reset), '\'') << ")";
        sass::string msg(strm.str());
        getopt_error(getopt, msg.c_str());
        return; // return after error
      }
      result.integer = matches[0]->enumid;
    }
    else {
      result.string = arg.c_str();
    }
    getopt->needsArgument->cb(getopt, result);
    getopt->needsArgumentWasShort = false;
    getopt->needsArgument = nullptr;
  }
  else if (!getopt->wasAssignment.empty()) {
    sass::sstream strm;
    strm << "option '";
    strm << "--" << getopt->lastArg->name;
    strm << "' doesn't allow an argument";
    sass::string msg(strm.str());
    getopt_error(getopt, msg.c_str());
    return; // return after error
  }
  else {
    // This is a regular argument
    getopt->args.push_back(arg);
  }

}

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

static void getopt_register_option(struct SassGetOpt* getopt,
  const char short_name, const char* long_name, const char* description,
  const bool boolean, const char* argument, const bool optional,
  const char* default_value, const struct SassGetOptEnum* enums,
  void (*cb) (struct SassGetOpt*, union SassOptionValue))
{
  getopt_guard(getopt->compiler, [&]() {
    if (default_value && enums && !find_option_enum(enums, default_value)) {
      sass::sstream strm;
      strm << "default '" << default_value << "' is not valid for option '--"
        << (long_name ? long_name : "") << "'";
      sass::string msg(strm.str());
      getopt_error(getopt, msg.c_str());
      return;
    }
    getopt->options.emplace_back(SassOption{ short_name, long_name,
      description, boolean, argument, optional, default_value, enums, cb });
  });
}

static void getopt_register_argument(struct SassGetOpt* getopt,
  bool optional, const char* name, void (*cb) (struct SassGetOpt*, const char*))
{
  getopt_guard(getopt->compiler, [&]() {
    getopt->arguments.emplace_back(SassArgument{ optional, name, cb });
  });
}

extern "C" {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Create a new GetOpt parser to help with parsing config from users
  // Optimized to act like GNU GetOpt Long to consume `argv` items
  // But can also be used to parse any other list of config strings
  struct SassGetOpt* ADDCALL sass_make_getopt(struct SassCompiler* compiler)
  {
    Compiler& cpl(Compiler::unwrap(compiler));
    struct SassGetOpt* getopt = nullptr;
    getopt_guard(cpl, [&]() { getopt = new struct SassGetOpt(cpl); });
    return getopt; // NULL on failure (error is set on the compiler)
  }
  // EO sass_make_getopt

  void ADDCALL sass_getopt_parse(struct SassGetOpt* getopt, const char* value)
  {
    getopt_guard(getopt->compiler, [&]() {
      getopt_parse(getopt, value);
    });
  }

  // Return string with the full help message describing all commands
  // This is formatted in a similar fashion as GNU tools using getopt
  char* ADDCALL sass_getopt_get_help(struct SassGetOpt* getopt)
  {
    char* help = nullptr;
    getopt_guard(getopt->compiler, [&]() {
      sass::sstream usage;
      getopt_print_help(getopt, usage);
      help = sass_copy_string(usage.str());
    });
    return help; // NULL on failure (error is set on the compiler)
  }
  // EO sass_getopt_get_help

  // Delete and finalize the GetOpt parser. Make sure to call
  // this before you want to start the actual compilation phase.
  void ADDCALL sass_delete_getopt(struct SassGetOpt* getopt)
  {
    if (getopt == nullptr) return;
    // Release memory in any case (also if the checks below fail)
    std::unique_ptr<struct SassGetOpt> owner(getopt);
    getopt_guard(getopt->compiler, [&]() {
      // Check for pending required option
      getopt_check_required_option(getopt);
      // Check for too many or not enough arguments
      // Skip this check if nothing is expected at all
      // This will simply store the arguments in `args`
      getopt_check_and_consume_arguments(getopt);
    });
  }
  // EO sass_delete_getopt

  // Register additional option that can be parsed
  void ADDCALL sass_getopt_register_option(struct SassGetOpt* getopt,
    // Short and long parameter names
    const char short_name,
    const char* long_name,
    // Description used in help/usage message
    const char* description,
    // Whether to act like a boolean
    const bool boolean,
    // Name of required argument
    const char* argument,
    // Make argument optional
    const bool optional,
    // Value used if the optional argument is omitted
    const char* default_value,
    // Arguments must be one of this enum
    const struct SassGetOptEnum* enums,
    // Callback function, where we pass back the given option value
    void (*cb) (struct SassGetOpt* getopt, union SassOptionValue value))
  {
    getopt_register_option(getopt, short_name, long_name, description,
      boolean, argument, optional, default_value, enums, cb);
  }
  // EO sass_getopt_register_option

  // Register additional argument that can be parsed
  void ADDCALL sass_getopt_register_argument(struct SassGetOpt* getopt,
    // Whether this argument is optional
    bool optional,
    // Name used in messages
    const char* name,
    // Callback function, where we pass back the given argument value
    void (*cb) (struct SassGetOpt* getopt, const char* value))
  {
    getopt_register_argument(getopt, optional, name, cb);
  }
  // EO sass_getopt_register_argument

  // Utility function to tell LibSass to register its default options
  void ADDCALL sass_getopt_populate_options(struct SassGetOpt* getopt)
  {

    /* enum: style */ getopt_register_option(getopt, 't', "style", "Set output style (nested, expanded, compact or compressed).", false, "STYLE", false, nullptr, style_options, getopt_set_output_style);
    /* enum: format */ getopt_register_option(getopt, 'f', "format", "Set explicit input syntax (scss, sass, css or auto).", false, "SYNTAX", true, "auto", format_options, getopt_set_input_format);
    /* path */ getopt_register_option(getopt, 'I', "include-path", "Add include path to look for imports.", false, "PATH", false, nullptr, nullptr, getopt_add_include_path);
    /* path */ getopt_register_option(getopt, '\0', "load-path", "Add include path to look for imports.", false, "PATH", false, nullptr, nullptr, getopt_add_include_path);
    /* path */ getopt_register_option(getopt, 'P', "plugin-path", "Add plugin path to auto load plugins.", false, "PATH", false, nullptr, nullptr, getopt_load_plugins);
    /* enum: mode */ getopt_register_option(getopt, 'm', "sourcemap", "Set how to create and emit source mappings.", false, "TYPE", true, "create", srcmap_options, getopt_set_srcmap_mode);
    /* bool */ getopt_register_option(getopt, '\0', "sourcemap-file-urls", "Emit absolute file:// urls in includes array.", true, nullptr, true, nullptr, nullptr, getopt_set_srcmap_file_urls);
    /* bool */ getopt_register_option(getopt, 'C', "sourcemap-contents", "Embed contents of imported files in source map.", true, nullptr, true, nullptr, nullptr, getopt_set_srcmap_contents);
    /* path */ getopt_register_option(getopt, 'M', "sourcemap-path", "Set path where source map file is saved.", false, "PATH", false, nullptr, nullptr, getopt_set_srcmap_path);
    /* int */ getopt_register_option(getopt, 'p', "precision", "Set floating-point precision for numbers.", false, "{0-12}", false, nullptr, nullptr, getopt_set_precision);
    /* bool */ // getopt_register_option(getopt, '\0', "unicode", "Enable or disable unicode in generated css output.", true, nullptr, false, nullptr, nullptr, getopt_set_unicode);
    /* bool */ getopt_register_option(getopt, 'l', "line-comments", "Emit comments showing original line numbers.", true, nullptr, false, nullptr, nullptr, cli_sass_compiler_set_line_numbers);
    /* bool */ getopt_register_option(getopt, '\0', "term-unicode", "Enable or disable terminal unicode output.", true, nullptr, false, nullptr, nullptr, getopt_set_term_unicode);
    /* bool */ getopt_register_option(getopt, '\0', "term-colors", "Enable or disable terminal ANSI color output.", true, nullptr, false, nullptr, nullptr, getopt_set_term_colors);
    /* bool */ getopt_register_option(getopt, '\0', "quiet", "Do not print any warnings to stderr.", false, nullptr, false, nullptr, nullptr, getopt_set_suppress_stderr);

  }
  // EO sass_getopt_populate_options

  // Utility function to tell LibSass to register its default arguments
  void ADDCALL sass_getopt_populate_arguments(struct SassGetOpt* getopt)
  {
    getopt_register_argument(getopt, false, "INPUT_FILE|--", cli_sass_compiler_input_file_arg);
    getopt_register_argument(getopt, true, "OUTPUT_FILE|--", cli_sass_compiler_output_file_arg);
  }
  // EO sass_getopt_populate_arguments

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}
