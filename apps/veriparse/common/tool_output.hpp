// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_APPS_TOOL_OUTPUT_HPP
#define VERIPARSE_APPS_TOOL_OUTPUT_HPP

#include <string>
#include <vector>

/**
 * @brief The files one run of a tool writes.
 *
 * Each output is either a file or a stream. A stream is a pipe, a device, or
 * a descriptor alias (`/dev/stdout`, `/dev/fd/N`, `/proc/self/fd/N`) reached
 * by the path or by any link it goes through, whatever the descriptor is
 * redirected to. Anything else is a file: the one its links lead to, created
 * if missing.
 *
 * commit() first checks that every file can be opened for writing, without
 * truncating it, and that no two outputs are the same file. If not, it
 * reports why and touches nothing: an existing file keeps its content and
 * its date. Then each output is opened once and written in place -- a file
 * replacing its content and keeping its permissions, owner and links, a
 * stream appended to. If a write fails part way (a full disk), every file
 * of the run written or created so far is discarded rather than left
 * incomplete: deleted, or emptied when other hard links share it.
 *
 * A file the check can open but the write cannot (an append-only file)
 * fails in the write, after the check.
 */
class OutputFiles
{
public:
    /**
     * @brief Queue `text` to be written into `path`.
     */
    void add(const std::string &path, const std::string &text);

    /**
     * @brief Check, then write, every queued output.
     *
     * @return false, after reporting why, when an output could not be
     * written.
     */
    bool commit();

    /// What check() found.
    enum class Check
    {
        up_to_date,  ///< every file holds what the run would write
        out_of_date, ///< at least one file is missing or holds something else
        error        ///< an output is a stream, or a file cannot be read
    };

    /**
     * @brief Compare every queued output with the file it would be written
     * to, and write nothing.
     *
     * A file is up to date when it holds the queued text, alone or after a
     * header the tool did not write: leading lines that are `//` comments
     * or blank, such as a licence banner a build adds to a generated file.
     * Each file that is not is reported. A stream cannot be compared and is
     * an error.
     */
    Check check();

private:
    struct Output
    {
        std::string path;
        std::string text;
    };
    std::vector<Output> m_outputs;
};

/**
 * @brief Write `text` into `path` (see OutputFiles).
 *
 * @return true when it was written.
 */
bool write_output_file(const std::string &path, const std::string &text);

/**
 * @brief True when `path` names a stream (see OutputFiles): nothing can be
 * written beside it.
 */
bool is_stream_output(const std::string &path);

/**
 * @brief Send the log to `log_file`, or to stderr when it is empty.
 *
 * A log file that cannot be opened is reported on stderr -- the log is not
 * available yet -- and false is returned, for the tool to exit 1 before
 * doing any work.
 */
bool setup_logging(const std::string &log_file);

#endif
