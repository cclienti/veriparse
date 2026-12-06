// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "tool_output.hpp"

#include <veriparse/logger/logger.hpp>

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <regex>
#include <system_error>

namespace fs = std::filesystem;

namespace
{

// What an output path names once its links are followed.
struct Target
{
    bool stream = false;
    fs::path file; // for a file: the one written, created or discarded
};

// A name that stands for an open descriptor: what it reaches is whatever the
// descriptor is redirected to, which may be a regular file.
bool is_descriptor_alias(const fs::path &path)
{
    static const std::regex alias("/dev/(stdout|stderr|fd/[0-9]+)|/proc/(self|[0-9]+)/fd/[0-9]+");
    return std::regex_match(path.lexically_normal().generic_string(), alias);
}

Target classify(const std::string &path)
{
    Target target;
    fs::path current = path;
    for(int depth = 0; depth < 40; ++depth) {
        if(is_descriptor_alias(current)) {
            target.stream = true;
            return target;
        }
        std::error_code ec;
        if(!fs::is_symlink(current, ec)) {
            break;
        }
        const fs::path next = fs::read_symlink(current, ec);
        if(ec) {
            break;
        }
        current = next.is_absolute() ? next : current.parent_path() / next;
    }
    std::error_code ec;
    const fs::file_status status = fs::status(current, ec);
    target.stream = fs::exists(status) && !fs::is_regular_file(status);
    target.file = current;
    return target;
}

// The reason the stream just opened, written or closed failed.
std::error_code stream_error()
{
    return errno != 0 ? std::error_code(errno, std::generic_category())
                      : std::make_error_code(std::io_errc::stream);
}

void report(const std::string &path, const std::error_code &error)
{
    LOG_ERROR << "cannot write output file '" << path << "': " << error.message();
}

// Leaves no incomplete content behind: deletes the file, or empties it when
// other hard links share it, since deleting one name would leave the
// content under the others.
void discard(const fs::path &file)
{
    std::error_code ec;
    if(!fs::is_regular_file(file, ec)) {
        return;
    }
    if(fs::hard_link_count(file, ec) > 1) {
        fs::resize_file(file, 0, ec);
    } else {
        fs::remove(file, ec);
    }
    if(ec) {
        LOG_WARNING << "cannot discard incomplete output file '" << file.string()
                    << "': " << ec.message();
    }
}

} // namespace

bool is_stream_output(const std::string &path) { return classify(path).stream; }

void OutputFiles::add(const std::string &path, const std::string &text)
{
    m_outputs.push_back({path, text});
}

bool OutputFiles::commit()
{
    const std::vector<Output> outputs = std::move(m_outputs);
    m_outputs.clear();

    std::vector<Target> targets;
    for(const Output &output : outputs) {
        targets.push_back(classify(output.path));
    }

    // Check every file without truncating it: appending neither empties nor
    // dates it. A stream is not opened twice -- closing a pipe ends its
    // reader. A file the check created is discarded if the run stops.
    std::vector<bool> created(outputs.size(), false);
    const auto stop = [&](std::size_t upto) {
        for(std::size_t i = 0; i < upto; ++i) {
            if(created[i]) {
                discard(targets[i].file);
            }
        }
        return false;
    };
    for(std::size_t i = 0; i < outputs.size(); ++i) {
        if(targets[i].stream) {
            continue;
        }
        std::error_code ec;
        created[i] = !fs::exists(targets[i].file, ec);
        errno = 0;
        std::ofstream probe(outputs[i].path, std::ios::app);
        if(!probe) {
            report(outputs[i].path, stream_error());
            return stop(i);
        }
        probe.close();
        for(std::size_t j = 0; j < i; ++j) {
            if(!targets[j].stream && fs::equivalent(targets[i].file, targets[j].file, ec)) {
                LOG_ERROR << "output files '" << outputs[j].path << "' and '" << outputs[i].path
                          << "' are the same file";
                return stop(i + 1);
            }
        }
    }

    // Write each output, opened once: a file replaced in place, a stream
    // appended to. A failure discards every file written or created so far;
    // one not reached yet is untouched.
    for(std::size_t i = 0; i < outputs.size(); ++i) {
        errno = 0;
        std::ofstream out(outputs[i].path, targets[i].stream ? std::ios::app : std::ios::trunc);
        if(out) {
            out << outputs[i].text;
            out.close();
        }
        if(!out) {
            report(outputs[i].path, stream_error());
            for(std::size_t j = 0; j < outputs.size(); ++j) {
                if(!targets[j].stream && (j <= i || created[j])) {
                    discard(targets[j].file);
                }
            }
            return false;
        }
    }
    return true;
}

namespace
{

// True when `header` holds only `//` comment lines and blank lines.
bool is_comment_header(const std::string &header)
{
    std::size_t begin = 0;
    while(begin < header.size()) {
        std::size_t end = header.find('\n', begin);
        if(end == std::string::npos) {
            // The header stops where the text starts: on a line boundary.
            return false;
        }
        const std::size_t first = header.find_first_not_of(" \t\r", begin);
        if(first < end && header.compare(first, 2, "//") != 0) {
            return false;
        }
        begin = end + 1;
    }
    return true;
}

// True when `content` is `text`, alone or after a comment header.
bool holds(const std::string &content, const std::string &text)
{
    if(content.size() < text.size() ||
       content.compare(content.size() - text.size(), text.size(), text) != 0) {
        return false;
    }
    return is_comment_header(content.substr(0, content.size() - text.size()));
}

} // namespace

OutputFiles::Check OutputFiles::check()
{
    const std::vector<Output> outputs = std::move(m_outputs);
    m_outputs.clear();

    Check result = Check::up_to_date;
    for(const Output &output : outputs) {
        const Target target = classify(output.path);
        if(target.stream) {
            LOG_ERROR << "cannot check output '" << output.path << "': it is not a file";
            return Check::error;
        }
        std::error_code ec;
        if(!fs::exists(target.file, ec)) {
            LOG_ERROR << "output file '" << output.path << "' is out of date: it does not exist";
            result = Check::out_of_date;
            continue;
        }
        errno = 0;
        std::ifstream in(output.path, std::ios::binary);
        std::string content;
        if(in) {
            content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        if(!in || in.bad()) {
            LOG_ERROR << "cannot read output file '" << output.path
                      << "': " << stream_error().message();
            return Check::error;
        }
        if(!holds(content, output.text)) {
            LOG_ERROR << "output file '" << output.path << "' is out of date";
            result = Check::out_of_date;
        }
    }
    return result;
}

bool setup_logging(const std::string &log_file)
{
    Veriparse::Logger::remove_all_sinks();
    if(log_file.empty()) {
        Veriparse::Logger::add_stderr_sink();
        return true;
    }
    if(const std::error_code error = Veriparse::Logger::add_text_sink(log_file)) {
        std::cerr << "error: cannot write log file '" << log_file << "': " << error.message()
                  << std::endl;
        return false;
    }
    return true;
}

bool write_output_file(const std::string &path, const std::string &text)
{
    OutputFiles outputs;
    outputs.add(path, text);
    return outputs.commit();
}
