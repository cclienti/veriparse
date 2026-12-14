// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/logger/logger.hpp>

#include <boost/log/core/core.hpp>
#include <boost/log/expressions/formatters/date_time.hpp>
#include <boost/log/expressions.hpp>
#include <boost/log/sinks/sync_frontend.hpp>
#include <boost/log/sinks/text_ostream_backend.hpp>
#include <boost/log/sources/severity_logger.hpp>
#include <boost/log/support/date_time.hpp>
#include <boost/log/trivial.hpp>
#include <boost/core/null_deleter.hpp>
#include <boost/log/utility/setup/common_attributes.hpp>
#include <boost/make_shared.hpp>

#include <cctype>
#include <cerrno>
#include <fstream>
#include <cstddef>

namespace Veriparse
{
namespace Logger
{

BOOST_LOG_ATTRIBUTE_KEYWORD(timestamp, "TimeStamp", boost::posix_time::ptime)
BOOST_LOG_ATTRIBUTE_KEYWORD(severity, "Severity", boost::log::trivial::severity_level)

#ifdef FULL_DEBUG
// log all messages
static const auto severity_level = boost::log::trivial::trace;
#elif DEBUG
// log debug but not trace
static const auto severity_level = boost::log::trivial::debug;
#else
// log all messages except debug and trace
static const auto severity_level = boost::log::trivial::info;
#endif

// specify the format of the log message
static boost::log::formatter &logger_get_formatter()
{
    static boost::log::formatter formatter =
        boost::log::expressions::stream
        << boost::log::expressions::format_date_time(timestamp, "[%Y-%m-%d, %H:%M:%S.%f]") << " "
        << "[" << boost::log::trivial::severity << "] " << boost::log::expressions::smessage;
    return formatter;
}

BOOST_LOG_GLOBAL_LOGGER_INIT(logger, boost::log::sources::severity_logger_mt)
{
    boost::log::sources::severity_logger_mt<boost::log::trivial::severity_level> logger;

    // add attributes
    logger.add_attribute("TimeStamp",
                         boost::log::attributes::local_clock()); // each log line gets a timestamp

    return logger;
}

// add stderr sink (std::clog)
void add_stderr_sink(void)
{
    typedef boost::log::sinks::synchronous_sink<boost::log::sinks::text_ostream_backend>
        ostream_sink_t;
    boost::shared_ptr<ostream_sink_t> ostream_sink = boost::make_shared<ostream_sink_t>();
    ostream_sink->locked_backend()->add_stream(
        boost::shared_ptr<std::ostream>(&std::clog, boost::null_deleter()));

    ostream_sink->set_formatter(logger_get_formatter());

    // Set debug level
    ostream_sink->set_filter(severity >= severity_level);

    // Enable auto-flushing after each log record written
    ostream_sink->locked_backend()->auto_flush(true);

    // register our sinks
    boost::log::core::get()->add_sink(ostream_sink);
}

// add stream sink
void add_stream_sink(std::shared_ptr<std::ostringstream> oss)
{
    typedef boost::log::sinks::synchronous_sink<boost::log::sinks::text_ostream_backend>
        ostream_sink_t;
    boost::shared_ptr<ostream_sink_t> ostream_sink = boost::make_shared<ostream_sink_t>();

    boost::shared_ptr<std::ostringstream> boss = boost::shared_ptr<std::ostringstream>(
        oss.get(), [oss](std::ostringstream *) mutable { oss.reset(); });

    ostream_sink->locked_backend()->add_stream(boss);
    ostream_sink->set_formatter(logger_get_formatter());

    // Set debug level
    ostream_sink->set_filter(severity >= severity_level);

    // Enable auto-flushing after each log record written
    ostream_sink->locked_backend()->auto_flush(true);

    // register our sinks
    boost::log::core::get()->add_sink(ostream_sink);
}

// add a text file sink
std::error_code add_text_sink(std::string const &filename)
{
    // The file is opened here, not by the first record as a text-file
    // backend would: a file that cannot be opened is reported now, and its
    // name is taken literally, not as a %-pattern.
    errno = 0;
    auto file = boost::make_shared<std::ofstream>(filename);
    if(!*file) {
        return errno != 0 ? std::error_code(errno, std::generic_category())
                          : std::make_error_code(std::io_errc::stream);
    }

    typedef boost::log::sinks::synchronous_sink<boost::log::sinks::text_ostream_backend>
        file_sink_t;
    boost::shared_ptr<file_sink_t> file_sink = boost::make_shared<file_sink_t>();
    file_sink->locked_backend()->add_stream(file);
    file_sink->set_formatter(logger_get_formatter());

    // Set debug level
    file_sink->set_filter(severity >= severity_level);

    // Enable auto-flushing after each log record written
    file_sink->locked_backend()->auto_flush(true);

    boost::log::core::get()->add_sink(file_sink);
    return {};
}

void flush(void) { boost::log::core::get()->flush(); }

void remove_all_sinks(void)
{
    flush();
    boost::log::core::get()->remove_all_sinks();
}

bool warning_enabled(void) { return boost::log::trivial::warning >= severity_level; }

bool info_enabled(void) { return boost::log::trivial::info >= severity_level; }

bool debug_enabled(void) { return boost::log::trivial::debug >= severity_level; }

bool trace_enabled(void) { return boost::log::trivial::trace >= severity_level; }

/// Where the argument list of the outermost function opens in a compiler
/// signature, or npos. The last parenthesis is not it: a lambda appends its
/// own list after the enclosing function's ("f(int)::<lambda(char)>" for
/// GCC, "f(int)::(anonymous class)::operator()(char) const" for Clang). The
/// list is the first parenthesis outside template brackets that follows a
/// name; the symbol of an operator function is part of the name.
static size_t argument_list_start(const std::string &name)
{
    static const std::string op = "operator";
    static const std::string decl = "decltype";
    int angle = 0;
    for(size_t i = 0; i < name.size(); ++i) {
        if(name.compare(i, op.size(), op) == 0) {
            const bool starts_name = i == 0 || name[i - 1] == ':' || name[i - 1] == ' ';
            size_t symbol = i + op.size();
            if(starts_name && symbol < name.size() &&
               !std::isalnum(static_cast<unsigned char>(name[symbol])) && name[symbol] != '_') {
                if(name.compare(symbol, 2, "()") == 0) {
                    symbol += 2;
                }
                const size_t open = name.find('(', symbol);
                i = (open == std::string::npos ? name.size() : open) - 1;
                continue;
            }
        }
        const char c = name[i];
        if(angle == 0 && name.compare(i, 7, "<lambda") == 0) {
            // A lambda outside any function: the scope before it is the tag.
            return i;
        }
        if(c == '(' && i >= decl.size() && name.compare(i - decl.size(), decl.size(), decl) == 0) {
            // decltype(...) in a return type is no argument list.
            int depth = 0;
            for(; i < name.size(); ++i) {
                if(name[i] == '(') {
                    ++depth;
                } else if(name[i] == ')' && --depth == 0) {
                    break;
                }
            }
            continue;
        }
        if(c == '<') {
            ++angle;
        } else if(c == '>' && angle > 0) {
            --angle;
        } else if(c == '(' && angle == 0 && i > 0 && name[i - 1] != ' ') {
            return i;
        }
    }
    return std::string::npos;
}

std::string get_class_name(const std::string &funcname)
{
    // An anonymous namespace names no class: drop it, as GCC
    // ("{anonymous}::") and Clang ("(anonymous namespace)::") spell it, so
    // that a free function in one is tagged with its own name.
    std::string name = funcname;
    for(const std::string anonymous : {"{anonymous}::", "(anonymous namespace)::"}) {
        for(size_t pos = name.find(anonymous); pos != std::string::npos;
            pos = name.find(anonymous)) {
            name.erase(pos, anonymous.size());
        }
    }

    // "<return type> <scope>::<class>::<function>(<args>)": the class is the
    // last scope before the function; a free function outside any namespace
    // is tagged with its own name.
    std::string reduced = name.substr(0, argument_list_start(name));

    const size_t last = reduced.rfind("::");
    if(last != std::string::npos) {
        reduced = reduced.substr(0, last);
        const size_t before = reduced.rfind("::");
        if(before != std::string::npos) {
            reduced = reduced.substr(before + 2);
        }
    }

    const size_t space = reduced.rfind(' ');
    if(space != std::string::npos) {
        reduced = reduced.substr(space + 1);
    }
    return reduced;
}

} // namespace Logger
} // namespace Veriparse
