// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
//
// Method bodies for PreprocessorScanner. The Flex-generated yylex lives
// in pp_scanner.cpp (built from pp_scanner.ll); everything else is here
// so the .ll stays focused on lexing.
//
// Derived from IEEE Std 1800-2017 §22 and IEEE Std 1364-2005 §19.

#include <parser/preprocessor/pp_scanner.hpp>
#include <parser/preprocessor/pp_driver.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/misc/bom.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

namespace Veriparse
{
namespace Parser
{

namespace
{

const std::set<std::string> &pass_through_directives()
{
    // Directives the preprocessor does not act on; emit verbatim and let
    // the main parser/scanner handle them. (§§19.1, 19.2, 19.6–19.10,
    // 22.7–22.12 — `timescale, `default_nettype, `line are consumed by
    // the main scanner today.) `resetall is handled separately because
    // per §22.3 it MUST NOT touch the macro table; it is still forwarded.
    static const std::set<std::string> set{
        "timescale",         "default_nettype",     "line",   "celldefine", "endcelldefine",
        "unconnected_drive", "nounconnected_drive", "pragma",
    };
    return set;
}

/// Maximum per-macro expansion depth. The spec example
/// `TOP(`TOP(...), `TOP(...)) demands depth >= 2; anything deeper than
/// this on the same macro almost certainly indicates infinite recursion.
constexpr int kMaxExpansionDepth = 64;

std::string trim_ws(const std::string &s)
{
    const auto is_ws = [](unsigned char c) { return std::isspace(c); };
    auto start = s.begin();
    while(start != s.end() && is_ws(static_cast<unsigned char>(*start))) {
        ++start;
    }
    auto end = s.end();
    while(end != start && is_ws(static_cast<unsigned char>(*(end - 1)))) {
        --end;
    }
    return std::string(start, end);
}

/// Result of resolve_actuals: status discriminates the three §22.5.1
/// outcomes. The Ok arm populates `resolved`; the error arms populate
/// the diagnostic fields the caller needs to log a contextual message.
struct ResolveActualsResult
{
    enum class Status
    {
        Ok,
        TooMany,
        MissingNoDefault,
    };
    Status status{Status::Ok};
    /// Number of raw actuals after trimming/collapsing — what the
    /// caller wants to report in a "too many" diagnostic.
    size_t actual_count{0};
    /// Name of the missing formal — populated when Status::MissingNoDefault.
    std::string missing_formal;
    /// Final resolved actuals, one per formal — populated when Status::Ok.
    std::vector<std::string> resolved;
};

/// Apply §22.5.1 actual-resolution rules in one place so the
/// Flex-driven call path (macro_call_arg_close) and the textual call
/// path (expand_body's synthetic-string recursion) cannot drift:
///   - trim each raw actual (whitespace between commas/parens is part
///     of the separator, not the actual);
///   - `X()` with no formals collapses to the zero-actual case;
///   - too many actuals is an error;
///   - whitespace-only actual against a defaulted formal uses the
///     default; missing actual against a defaulted formal uses the
///     default; missing actual against a non-defaulted formal is an
///     error.
/// Caller logs the diagnostic so the file/line context fits its scope
/// (use-site `m_filename`/`yylineno` vs. defining-site of an outer
/// macro currently being expanded).
ResolveActualsResult resolve_actuals(const Macro &m, std::vector<std::string> raw_actuals)
{
    ResolveActualsResult r;
    for(auto &a : raw_actuals) {
        a = trim_ws(a);
    }
    if(raw_actuals.size() == 1 && raw_actuals.front().empty() && m.formals.empty()) {
        raw_actuals.clear();
    }
    r.actual_count = raw_actuals.size();
    if(raw_actuals.size() > m.formals.size()) {
        r.status = ResolveActualsResult::Status::TooMany;
        return r;
    }
    r.resolved.reserve(m.formals.size());
    for(size_t i = 0; i < m.formals.size(); ++i) {
        const Formal &f = m.formals[i];
        if(i >= raw_actuals.size()) {
            if(!f.has_default) {
                r.status = ResolveActualsResult::Status::MissingNoDefault;
                r.missing_formal = f.name;
                return r;
            }
            r.resolved.push_back(f.default_text);
            continue;
        }
        const std::string &actual = raw_actuals[i];
        if(actual.empty() && f.has_default) {
            r.resolved.push_back(f.default_text);
        } else {
            r.resolved.push_back(actual);
        }
    }
    return r;
}

/// Source-agnostic scanner for a function-like macro call's actual-argument
/// list, per the §22.5.1 grammar. Pulls characters from `next`, which
/// returns the next input character or -1 at end-of-input, starting one
/// character past the opening '('. It splits actuals on a depth-0 comma and
/// stops after consuming the matching depth-0 ')'. Counting is matched-pair
/// aware across () [] {}; "..." regular strings (with \-escapes) are opaque,
/// as are \escaped-identifiers, so neither hides a separator nor leaks one.
///
/// Returns ArgScan::Ok once the closing ')' has been consumed (the caller's
/// cursor is then positioned one past it), or ArgScan::Unterminated if the
/// input ends first. This is the single source of truth for the arg-list
/// grammar: feed it a string cursor (collect_actuals_textual, below) or, in
/// the future, a yyinput()-backed cursor to retire the Flex MACRO_CALL_ARGS
/// states — both then share one implementation and cannot drift.
///
/// What this deliberately does NOT model (and would need to, if a caller
/// ever fed it text containing these): synthetic-string delimiters `" ... `"
/// and token-paste `` carry no special meaning here — they fall through as
/// ordinary backtick/quote characters. Neither appears inside a real macro
/// call's actuals, but a future spec extension could expose the gap.
enum class ArgScan
{
    Ok,
    Unterminated,
};

template <class Next> ArgScan scan_actuals(Next &&next, std::vector<std::string> &actuals)
{
    actuals.clear();
    actuals.emplace_back();
    int depth = 0;
    for(int c = next(); c != -1; c = next()) {
        if(c == '(' || c == '[' || c == '{') {
            actuals.back().push_back(static_cast<char>(c));
            ++depth;
            continue;
        }
        if(c == ')') {
            if(depth == 0) {
                return ArgScan::Ok; // ')' consumed; caller cursor is now past it
            }
            actuals.back().push_back(static_cast<char>(c));
            --depth;
            continue;
        }
        if(c == ']' || c == '}') {
            actuals.back().push_back(static_cast<char>(c));
            if(depth > 0) {
                --depth;
            }
            continue;
        }
        if(c == ',' && depth == 0) {
            actuals.emplace_back();
            continue;
        }
        if(c == '"') {
            actuals.back().push_back('"');
            for(int d = next(); d != -1; d = next()) {
                actuals.back().push_back(static_cast<char>(d));
                if(d == '\\') {
                    const int e = next();
                    if(e == -1) {
                        break;
                    }
                    actuals.back().push_back(static_cast<char>(e));
                } else if(d == '"') {
                    break;
                }
            }
            continue;
        }
        if(c == '\\') {
            // \escaped-identifier runs to the next whitespace (§22.5.1).
            // The terminating whitespace is captured into the actual, just
            // as the earlier index-based scan left it for the following
            // iteration to append — trimming drops it later, so this is
            // faithful.
            actuals.back().push_back('\\');
            for(int d = next(); d != -1; d = next()) {
                actuals.back().push_back(static_cast<char>(d));
                if(std::isspace(static_cast<unsigned char>(d))) {
                    break;
                }
            }
            continue;
        }
        actuals.back().push_back(static_cast<char>(c));
    }
    return ArgScan::Unterminated;
}

/// Thin string-cursor adapter over scan_actuals: collects the actuals of a
/// function-like call embedded in `body`, starting at `start` (one past the
/// opening '('). On success `*end_pos` is set one past the matching ')'.
/// Returns false if the body ends before that ')'.
bool collect_actuals_textual(const std::string &body, size_t start,
                             std::vector<std::string> &actuals, size_t *end_pos)
{
    size_t i = start;
    const auto next = [&]() -> int {
        return i < body.size() ? static_cast<unsigned char>(body[i++]) : -1;
    };
    if(scan_actuals(next, actuals) != ArgScan::Ok) {
        return false;
    }
    *end_pos = i; // next() has consumed through the closing ')'
    return true;
}

/// The §22.5.1 body escapes a macro body uses -- `", `\`" and `` --
/// each once, in order of first appearance and separated by ", ", or
/// an empty string when there is none. Regular string literals are
/// skipped: a `" inside "..." belongs to the string (§22.5.1). Used to
/// warn about these SystemVerilog-only escapes in Verilog mode.
std::string sv_body_escapes(const std::string &body)
{
    std::string found;
    const auto note = [&found](const char *escape) {
        if(found.find(escape) == std::string::npos) {
            found += found.empty() ? "" : ", ";
            found += escape;
        }
    };
    size_t i = 0;
    while(i < body.size()) {
        const char c = body[i];
        if(c == '`' && i + 1 < body.size()) {
            if(body.compare(i + 1, 3, "\\`\"") == 0) {
                note("`\\`\"");
                i += 4;
            } else if(body[i + 1] == '"') {
                note("`\"");
                i += 2;
            } else if(body[i + 1] == '`') {
                note("``");
                i += 2;
            } else {
                ++i;
            }
            continue;
        }
        if(c == '"') {
            for(++i; i < body.size() && body[i] != '"'; ++i) {
                if(body[i] == '\\') {
                    ++i;
                }
            }
        }
        ++i;
    }
    return found;
}

/// Textual processing of a macro body before it gets pushed back into
/// the input stream:
///   - identifier-aware substitution of formal arguments (§22.5.1)
///   - body escapes, in both modes (see sv_body_escapes for the Verilog
///     mode warning):
///       `"        emits a plain "  (synthetic string delimiter, §22.5.1)
///       `\`"      emits \"          (escaped quote inside a synthetic string)
///       ``        emits nothing     (token paste, no whitespace introduced)
///   - nested-macro re-expansion inside `" ... `" synthetic
///     strings (§22.5.1): an inner `IDENT is looked up in the macro
///     table and its body inlined. Outside synthetic strings, nested
///     `IDENT references are left in the emitted body so the Flex
///     scanner picks them up on re-scan — but inside a synthetic
///     string the result reaches the main scanner as a regular "..."
///     literal which is opaque to directive scanning, so we must
///     resolve here.
///
/// Regular string literals "..." inside the body are copied verbatim
/// per §22.5.1 ("Macro substitution and argument substitution shall not
/// occur within string literals.") so a formal whose name happens to
/// appear inside a "..." is not substituted.
///
/// Function-like nested refs inside a synthetic string are also
/// expanded here, using collect_actuals_textual to mirror the Flex
/// MACRO_CALL_ARGS rules on the body string.
std::string expand_body(const Macro &macro, const std::vector<std::string> &actuals,
                        MacroTable *table = nullptr, int recursion_depth = 0,
                        bool textual_expand_refs = false, PreprocessorDriver *driver = nullptr)
{
    const std::string &body = macro.body;
    const std::vector<Formal> &formals = macro.formals;
    const bool has_formals = macro.has_args && !formals.empty();
    bool in_synthetic = false;
    // When expanding a nested macro inside a synthetic string the result
    // gets inlined as text instead of going back through Flex re-scan,
    // so we have to resolve every `IDENT here — not just the ones that
    // happen to sit inside a `"..."` region of the nested body.
    const auto must_expand_ref = [&]() { return in_synthetic || textual_expand_refs; };

    const auto isid_start = [](unsigned char ch) { return std::isalpha(ch) || ch == '_'; };
    const auto isid_cont = [](unsigned char ch) {
        return std::isalnum(ch) || ch == '_' || ch == '$';
    };

    std::string out;
    out.reserve(body.size() * 2);

    size_t i = 0;
    while(i < body.size()) {
        const char c = body[i];

        // Body escapes (§22.5.1). Checked before regular-string
        // handling so a leading `" opens a synthetic-string region
        // rather than being treated as a stray backtick + " sequence.
        // IEEE 1364-2005 has no such escapes; they are processed in
        // Verilog mode too, as iverilog does, and define_finish warns.
        if(c == '`' && i + 1 < body.size()) {
            // `\`" — 4 chars: ` \ ` " → emit \" (does not toggle the
            // synthetic-string region — that's exactly what makes it
            // an *escape*).
            if(body[i + 1] == '\\' && i + 3 < body.size() && body[i + 2] == '`' &&
               body[i + 3] == '"') {
                out += "\\\"";
                i += 4;
                continue;
            }
            // `" — emit a plain quote and toggle the synthetic-string
            // region. The open and close use the same delimiter
            // (§22.5.1), so a simple toggle is faithful.
            if(body[i + 1] == '"') {
                out += '"';
                i += 2;
                in_synthetic = !in_synthetic;
                continue;
            }
            // `` — token paste, no character emitted.
            if(body[i + 1] == '`') {
                i += 2;
                continue;
            }
            // Inside a synthetic-string region (or once we have already
            // descended into a textual recursion), `IDENT is a nested
            // macro reference. Look it up and inline the body
            // (recursive, depth-capped). Object-like is substituted
            // directly; function-like looks ahead for '(' and runs the
            // textual arg collector below.
            if(must_expand_ref() && table != nullptr &&
               isid_start(static_cast<unsigned char>(body[i + 1]))) {
                size_t j = i + 1;
                while(j < body.size() && isid_cont(static_cast<unsigned char>(body[j]))) {
                    ++j;
                }
                const std::string ident = body.substr(i + 1, j - (i + 1));
                Macro *nested = table->find(ident);
                if(nested == nullptr) {
                    // Unknown reference — leave it literal; the spec
                    // allows the parser to surface the issue.
                    out += '`';
                    out += ident;
                    i = j;
                    continue;
                }
                if(nested->has_args) {
                    // Look ahead past whitespace for the opening '('.
                    // §22.5.1 permits whitespace between the macro name
                    // and the parenthesis. If '(' is absent the use is
                    // degenerate; emit literally and move on.
                    size_t k = j;
                    while(k < body.size() && std::isspace(static_cast<unsigned char>(body[k]))) {
                        ++k;
                    }
                    if(k >= body.size() || body[k] != '(') {
                        if(driver) {
                            driver->note_error();
                        }
                        LOG_ERROR << "file \"" << macro.defined_filename << "\", line "
                                  << macro.defined_line << ": in body of macro '" << macro.name
                                  << "', function-like macro '" << ident
                                  << "' inside a synthetic string is missing its '('";
                        out += '`';
                        out += ident;
                        i = j;
                        continue;
                    }

                    // Gather raw actuals from after the '('. The
                    // collector mirrors the Flex MACRO_CALL_ARGS rules
                    // textually so commas inside matched pairs or
                    // string literals don't split actuals.
                    std::vector<std::string> raw_actuals;
                    size_t end_pos = 0;
                    if(!collect_actuals_textual(body, k + 1, raw_actuals, &end_pos)) {
                        if(driver) {
                            driver->note_error();
                        }
                        LOG_ERROR << "file \"" << macro.defined_filename << "\", line "
                                  << macro.defined_line << ": in body of macro '" << macro.name
                                  << "', unterminated call to '" << ident
                                  << "' inside a synthetic string";
                        out += '`';
                        out += ident;
                        i = j;
                        continue;
                    }

                    // §22.5.1 actual-resolution shared with the
                    // Flex-driven call path. Diagnostics use the
                    // defining-site of the outer macro since that's the
                    // location of the actual textual error.
                    auto rr = resolve_actuals(*nested, std::move(raw_actuals));
                    if(rr.status == ResolveActualsResult::Status::TooMany) {
                        if(driver) {
                            driver->note_error();
                        }
                        LOG_ERROR << "file \"" << macro.defined_filename << "\", line "
                                  << macro.defined_line << ": in body of macro '" << macro.name
                                  << "', macro '" << ident << "' expects " << nested->formals.size()
                                  << " argument(s), got " << rr.actual_count;
                        out += '`';
                        out += ident;
                        i = end_pos;
                        continue;
                    }
                    if(rr.status == ResolveActualsResult::Status::MissingNoDefault) {
                        if(driver) {
                            driver->note_error();
                        }
                        LOG_ERROR << "file \"" << macro.defined_filename << "\", line "
                                  << macro.defined_line << ": in body of macro '" << macro.name
                                  << "', macro '" << ident << "' missing argument '"
                                  << rr.missing_formal << "' (no default specified)";
                        out += '`';
                        out += ident;
                        i = end_pos;
                        continue;
                    }
                    if(recursion_depth + 1 >= kMaxExpansionDepth) {
                        if(driver) {
                            driver->note_error();
                        }
                        LOG_ERROR << "file \"" << macro.defined_filename << "\", line "
                                  << macro.defined_line << ": in body of macro '" << macro.name
                                  << "', macro '" << ident << "' synthetic-string expansion "
                                  << "depth exceeded " << kMaxExpansionDepth
                                  << " — likely infinite recursion";
                        out += '`';
                        out += ident;
                        i = end_pos;
                        continue;
                    }
                    out += expand_body(*nested, rr.resolved, table, recursion_depth + 1,
                                       /*textual_expand_refs*/ true, driver);
                    i = end_pos;
                    continue;
                }
                if(recursion_depth + 1 >= kMaxExpansionDepth) {
                    if(driver) {
                        driver->note_error();
                    }
                    LOG_ERROR << "file \"" << macro.defined_filename << "\", line "
                              << macro.defined_line << ": in body of macro '" << macro.name
                              << "', macro '" << ident << "' synthetic-string expansion depth "
                              << "exceeded " << kMaxExpansionDepth
                              << " — likely infinite recursion";
                    out += '`';
                    out += ident;
                    i = j;
                    continue;
                }
                out += expand_body(*nested, /*actuals*/ {}, table, recursion_depth + 1,
                                   /*textual_expand_refs*/ true, driver);
                i = j;
                continue;
            }
        }

        // Regular string literal — copy verbatim; no substitution inside.
        if(c == '"') {
            out += c;
            ++i;
            while(i < body.size()) {
                const char d = body[i];
                out += d;
                ++i;
                if(d == '\\' && i < body.size()) {
                    out += body[i];
                    ++i;
                } else if(d == '"') {
                    break;
                }
            }
            continue;
        }

        // Escaped identifier `\foo` extends to whitespace — copy as is.
        if(c == '\\') {
            out += c;
            ++i;
            while(i < body.size() && !std::isspace(static_cast<unsigned char>(body[i]))) {
                out += body[i];
                ++i;
            }
            continue;
        }

        // Identifier — candidate for formal substitution.
        if(isid_start(static_cast<unsigned char>(c))) {
            const size_t start = i;
            while(i < body.size() && isid_cont(static_cast<unsigned char>(body[i]))) {
                ++i;
            }
            const std::string ident = body.substr(start, i - start);
            if(has_formals) {
                const auto it = std::find_if(formals.begin(), formals.end(),
                                             [&](const Formal &f) { return f.name == ident; });
                if(it != formals.end()) {
                    out += actuals[static_cast<size_t>(it - formals.begin())];
                    continue;
                }
            }
            out += ident;
            continue;
        }

        out += c;
        ++i;
    }
    return out;
}

} // namespace

PreprocessorScanner::PreprocessorScanner(std::istream *in, std::ostream *out,
                                         const std::string &filename, PreprocessorDriver &driver)
    : yyFlexLexer(in, out), m_driver(driver), m_output(out), m_filename(filename)
{
}

PreprocessorScanner::~PreprocessorScanner()
{
    while(!m_frames.empty()) {
        m_frames.pop_back();
    }
}

bool PreprocessorScanner::emitting() const { return m_driver.conditionals().emitting(); }

void PreprocessorScanner::emit(const char *text)
{
    write_text(text, std::char_traits<char>::length(text));
}

void PreprocessorScanner::emit(const std::string &text) { write_text(text.data(), text.size()); }

void PreprocessorScanner::write_text(const char *data, size_t n)
{
    const bool in_expansion = !at_file_end();
    if(!emitting()) {
        if(!in_expansion) {
            emit_line_end(static_cast<int>(std::count(data, data + n, '\n')));
        }
        return;
    }
    LexerOutput(data, static_cast<int>(n));
    if(in_expansion) {
        m_line_drift += static_cast<int>(std::count(data, data + n, '\n'));
    } else if(m_line_drift != 0 && n == 1 && data[0] == '\n') {
        // The line that starts here is source line yylineno: say so.
        m_driver.emit_line_marker(*m_output, yylineno, m_filename, 0);
        m_line_drift = 0;
    }
}

void PreprocessorScanner::emit_line_end(int count)
{
    if(!at_file_end()) {
        return;
    }
    for(int i = 0; i < count; ++i) {
        LexerOutput("\n", 1);
    }
}

int PreprocessorScanner::source_line() const
{
    int line = yylineno;
    for(auto it = m_frames.rbegin(); it != m_frames.rend() && it->expanding_macro; ++it) {
        line = it->saved_line;
    }
    return line;
}

void PreprocessorScanner::handle_backtick(const char *name_after_tick)
{
    const std::string name(name_after_tick);

    // Conditional directives are recognised unconditionally — they
    // drive the emit/skip state machine.
    if(name == "ifdef") {
        cond_set_kind_ifdef();
        begin_cond_name();
        return;
    }
    if(name == "ifndef") {
        cond_set_kind_ifndef();
        begin_cond_name();
        return;
    }
    if(name == "elsif") {
        cond_set_kind_elsif();
        begin_cond_name();
        return;
    }
    if(name == "else") {
        cond_apply_else();
        return;
    }
    if(name == "endif") {
        cond_apply_endif();
        return;
    }

    // In a skipped region, swallow the rest of the directive line.
    // §22.6 says ignored lines must remain lex-valid; we discard them
    // here without applying their effects (e.g. a `define inside an
    // inactive `ifdef does not define anything).
    if(!emitting()) {
        begin_skip_to_eol();
        return;
    }

    if(name == "define") {
        m_pending_name.clear();
        begin_define_name();
        return;
    }
    if(name == "undef") {
        begin_undef_name();
        return;
    }
    if(name == "include") {
        begin_include_arg();
        return;
    }
    if(name == "__FILE__") {
        // §22.13: SV-only. Expand to the path of the current input
        // file, as a quoted string literal.
        if(!m_driver.get_sv_mode()) {
            LOG_WARNING << "file \"" << m_filename << "\", line " << source_line()
                        << ": `__FILE__ is SystemVerilog-only (§22.13)";
        }
        emit(std::string("\"") + m_filename + "\"");
        return;
    }
    if(name == "__LINE__") {
        // §22.13: SV-only. Expand to the current input line number, as
        // a simple decimal number.
        if(!m_driver.get_sv_mode()) {
            LOG_WARNING << "file \"" << m_filename << "\", line " << source_line()
                        << ": `__LINE__ is SystemVerilog-only (§22.13)";
        }
        emit(std::to_string(source_line()));
        return;
    }
    if(name == "undefineall") {
        // §22.5.3, SV-only.
        if(!m_driver.get_sv_mode()) {
            LOG_WARNING << "file \"" << m_filename << "\", line " << source_line()
                        << ": `undefineall is SystemVerilog-only (§22.5.3)";
        }
        m_driver.macros().undef_all();
        return;
    }
    if(name == "resetall") {
        // §22.3: resets directive-state defaults but explicitly does
        // NOT touch the macro table. We have no directive state of our
        // own to reset: the pass-through directives' state — `timescale,
        // `default_nettype — is owned by the main scanner, so the
        // directive is forwarded for it to reset.
        emit("`resetall");
        return;
    }

    // Pass-through directives — emit `<name> verbatim; the args that
    // follow on the same line fall through INITIAL rules and are
    // emitted as text.
    if(pass_through_directives().count(name)) {
        emit("`");
        emit(name);
        return;
    }

    // Macro use — expand if defined, warn-and-pass-through otherwise.
    Macro *m = m_driver.macros().find(name);
    if(m) {
        if(m->has_args) {
            // Function-like: collect '(...)' from the live input and
            // expand it synchronously (see expand_macro_call).
            expand_macro_call(m, /*from_include*/ false);
            return;
        }
        // Object-like: route through expand_body so the body escapes
        // (`", `\`", ``) are processed even without formals.
        if(m->expansion_depth >= kMaxExpansionDepth) {
            m_driver.note_error();
            LOG_ERROR << "file \"" << m_filename << "\", line " << source_line() << ": macro '"
                      << name << "' expansion depth exceeded " << kMaxExpansionDepth
                      << " — likely infinite recursion";
            return;
        }
        const std::string expanded =
            expand_body(*m, /*actuals*/ {}, &m_driver.macros(), 0, false, &m_driver);
        auto stream = std::make_unique<std::istringstream>(expanded);
        push_buffer(std::move(stream), m_filename, m);
        return;
    }

    LOG_WARNING << "file \"" << m_filename << "\", line " << source_line()
                << ": unknown compiler directive '`" << name << "' — passing through";
    emit("`");
    emit(name);
}

void PreprocessorScanner::define_finish()
{
    if(m_pending_name.empty()) {
        return; // already reported
    }
    if(!m_driver.get_sv_mode()) {
        const std::string escapes = sv_body_escapes(m_pending_body);
        if(!escapes.empty()) {
            LOG_WARNING << "file \"" << m_filename << "\", line " << m_pending_line << ": "
                        << escapes << " in the body of macro '" << m_pending_name
                        << "' is SystemVerilog-only (§22.5.1)";
        }
    }
    m_driver.macros().define(m_pending_name, m_pending_has_args, m_pending_formals, m_pending_body,
                             m_filename, source_line());
    m_pending_name.clear();
    m_pending_body.clear();
    m_pending_formals.clear();
    m_pending_has_args = false;
}

// ---------------------------------------------------------------------
// Function-like macro call: collect the actual-argument list directly
// from the live input and expand it synchronously.
//
// This pulls characters with yyinput() — which keeps yylineno correct
// across multi-line calls and pops nothing on its own — and splits them
// with the shared scan_actuals grammar (the same one expand_body uses
// for nested synthetic-string calls). It replaces the former
// MACRO_CALL_PRE / MACRO_CALL_ARGS / MACRO_CALL_STRING Flex states so
// the §22.5.1 arg-list grammar lives in exactly one place.
//
// `from_include` is set when the call is the argument of an `include
// (§22.5.1 last paragraph): error recovery drops the rest of the
// directive line, and the successful expansion is fed back through
// INCLUDE_ARG rather than INITIAL.
// ---------------------------------------------------------------------

void PreprocessorScanner::expand_macro_call(Macro *m, bool from_include)
{
    // A call whose actuals span lines consumes source newlines: the next
    // source newline makes them up with a `line marker.
    m_consumed_newlines = 0;
    expand_macro_call_impl(m, from_include);
    m_line_drift -= m_consumed_newlines;
    m_consumed_newlines = 0;
}

void PreprocessorScanner::expand_macro_call_impl(Macro *m, bool from_include)
{
    // Character source over the live buffer. yyinput() returns 0 at the
    // end of the current buffer; pop to the parent (mirroring the old
    // <<EOF>> rule the MACRO_CALL states relied on) so a call whose '('
    // or actuals sit beyond a macro-expansion boundary still resolves,
    // and surface a genuine top-level EOF as -1.
    const auto next = [this]() -> int {
        for(;;) {
            const int c = yyinput();
            if(c != 0) {
                if(c == '\n' && at_file_end()) {
                    ++m_consumed_newlines;
                }
                return c;
            }
            if(!on_eof()) {
                return -1;
            }
        }
    };

    // §22.5.1 allows whitespace between the macro name and '('. Regular
    // calls are additionally lenient about newlines (multi-line
    // invocation); inside an `include argument the directive line ends at
    // the newline, so a newline before '(' is an error.
    int c = next();
    while(c == ' ' || c == '\t' || (c == '\n' && !from_include)) {
        c = next();
    }
    if(c != '(') {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line()
                  << ": function-like macro '" << m->name << "' requires '(' after its name";
        if(c == '\n') {
            // Newline before '(' — reachable only for an `include call;
            // the directive line ends here. Emit it and return to INITIAL
            // (the old MACRO_CALL_PRE from-include `\n` rule did the same)
            // so the next line is scanned as ordinary source rather than a
            // continued `include argument.
            emit("\n");
            begin_initial();
        } else if(from_include) {
            // Stray token on an `include line: drop the rest of it so it
            // does not leak into the output (matches INCLUDE_TAIL).
            begin_skip_to_eol();
        }
        // Regular call: the offending char is dropped and scanning
        // resumes in INITIAL, exactly as the old MACRO_CALL_PRE '.' rule.
        return;
    }

    std::vector<std::string> raw;
    if(scan_actuals(next, raw) != ArgScan::Ok) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line()
                  << ": unterminated call to '" << m->name << "'";
        if(from_include) {
            begin_skip_to_eol();
        }
        return;
    }

    // §22.5.1 actual-resolution shared with expand_body's synthetic-string
    // textual recursion. Diagnostics use the use-site (current file/line)
    // since that is where the bad call was written. On any error the
    // collected '(...)' has already been consumed; an `include call drops
    // the rest of the line, a regular call just returns to INITIAL.
    auto rr = resolve_actuals(*m, std::move(raw));
    if(rr.status == ResolveActualsResult::Status::TooMany) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line() << ": macro '"
                  << m->name << "' expects " << m->formals.size() << " argument(s), got "
                  << rr.actual_count;
        if(from_include) {
            begin_skip_to_eol();
        }
        return;
    }
    if(rr.status == ResolveActualsResult::Status::MissingNoDefault) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line() << ": macro '"
                  << m->name << "' missing argument '" << rr.missing_formal
                  << "' (no default specified)";
        if(from_include) {
            begin_skip_to_eol();
        }
        return;
    }

    if(m->expansion_depth >= kMaxExpansionDepth) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line() << ": macro '"
                  << m->name << "' expansion depth exceeded " << kMaxExpansionDepth
                  << " — likely infinite recursion";
        if(from_include) {
            begin_skip_to_eol();
        }
        return;
    }

    const std::string expanded =
        expand_body(*m, rr.resolved, &m_driver.macros(), 0, false, &m_driver);
    auto stream = std::make_unique<std::istringstream>(expanded);
    push_buffer(std::move(stream), m_filename, m);
    // §22.5.1 last paragraph: a call that came from an `include argument
    // feeds its "..."/<...> expansion back through INCLUDE_ARG.
    if(from_include) {
        begin_include_arg();
    }
}

void PreprocessorScanner::undef_apply(const char *name) { m_driver.macros().undef(name); }

void PreprocessorScanner::include_open(const char *quoted_or_angled)
{
    std::string raw(quoted_or_angled);
    if(raw.size() < 2) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line()
                  << ": malformed `include argument";
        return;
    }
    const bool is_angle = (raw.front() == '<' && raw.back() == '>');
    const bool is_quote = (raw.front() == '"' && raw.back() == '"');
    if(!is_angle && !is_quote) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line()
                  << ": `include argument must be \"file\" or <file>";
        return;
    }
    if(is_angle && !m_driver.get_sv_mode()) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line()
                  << ": angle-bracket `include <...> requires SystemVerilog mode (§22.4)";
        return;
    }

    const std::string name = raw.substr(1, raw.size() - 2);
    const std::string resolved = m_driver.resolve_quoted_include(name);
    if(resolved.empty()) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line()
                  << ": cannot find include file \"" << name << "\"";
        return;
    }

    if(static_cast<int>(m_frames.size()) >= m_driver.max_include_depth()) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line()
                  << ": `include nesting depth exceeds limit (" << m_driver.max_include_depth()
                  << ")";
        return;
    }

    auto stream = std::make_unique<std::ifstream>(resolved);
    if(!stream->good()) {
        m_driver.note_error();
        LOG_ERROR << "could not open include file \"" << resolved << "\"";
        return;
    }
    Misc::skip_utf8_bom(*stream);

    // §22.12: emit a level-1 line marker so downstream diagnostics point
    // into the included file.
    if(emitting()) {
        m_driver.emit_line_marker(*m_output, 1, resolved, 1);
        m_line_drift = 0;
    }
    push_buffer(std::move(stream), resolved, nullptr);
}

void PreprocessorScanner::include_expand_macro(const char *name_after_tick)
{
    // §22.5.1 last paragraph: `include can be followed by a macro that
    // expands to the quoted (or angle-bracket) filename. SV-only.
    // Object-like is resolved inline; function-like is collected and
    // expanded by expand_macro_call, which feeds the resulting "..."/<...>
    // back through INCLUDE_ARG.
    // Recovery for any early-return error path: stay out of INCLUDE_ARG
    // so the next token on the directive line isn't re-classified as
    // another `include argument and reported a second time.
    const auto bail = [this]() { begin_skip_to_eol(); };
    const std::string name(name_after_tick);
    if(!m_driver.get_sv_mode()) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line()
                  << ": macro-as-filename in `include is SystemVerilog-only (§22.5.1)";
        bail();
        return;
    }
    Macro *m = m_driver.macros().find(name);
    if(!m) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line()
                  << ": undefined macro '" << name << "' in `include argument";
        bail();
        return;
    }
    if(m->expansion_depth >= kMaxExpansionDepth) {
        m_driver.note_error();
        LOG_ERROR << "file \"" << m_filename << "\", line " << source_line() << ": macro '" << name
                  << "' expansion depth exceeded " << kMaxExpansionDepth;
        bail();
        return;
    }
    if(m->has_args) {
        // Function-like (§22.5.1 last paragraph): collect '(...)' from the
        // live input and expand it; expand_macro_call feeds the resulting
        // "..."/<...> back through INCLUDE_ARG.
        expand_macro_call(m, /*from_include*/ true);
        return;
    }
    const std::string expanded =
        expand_body(*m, /*actuals*/ {}, &m_driver.macros(), 0, false, &m_driver);
    auto stream = std::make_unique<std::istringstream>(expanded);
    push_buffer(std::move(stream), m_filename, m);
}

void PreprocessorScanner::cond_apply_name(const char *name)
{
    const bool defined = m_driver.macros().is_defined(name);
    switch(m_pending_cond_kind) {
    case CondKind::Ifdef:
        m_driver.conditionals().push_ifdef(defined, m_filename, source_line());
        break;
    case CondKind::Ifndef:
        m_driver.conditionals().push_ifndef(defined, m_filename, source_line());
        break;
    case CondKind::Elsif:
        m_driver.conditionals().handle_elsif(defined, m_filename, source_line());
        break;
    }
}

void PreprocessorScanner::cond_apply_else()
{
    m_driver.conditionals().handle_else(m_filename, source_line());
}

void PreprocessorScanner::cond_apply_endif()
{
    m_driver.conditionals().handle_endif(m_filename, source_line());
}

void PreprocessorScanner::push_buffer(std::unique_ptr<std::istream> stream,
                                      const std::string &filename, Macro *macro_or_null)
{
    // 16384 == Flex's default YY_BUF_SIZE; the macro is only in scope
    // inside the generated scanner, so re-state it here.
    struct yy_buffer_state *buf = yy_create_buffer(stream.get(), 16384);
    yypush_buffer_state(buf);

    if(macro_or_null) {
        macro_or_null->expansion_depth++;
    }

    Frame f;
    f.buffer = buf;
    f.owned_stream = std::move(stream);
    f.filename = m_filename;
    f.saved_line = yylineno;
    f.expanding_macro = macro_or_null;
    m_frames.push_back(std::move(f));

    m_filename = filename;
    yylineno = 1;
}

bool PreprocessorScanner::on_eof()
{
    if(m_frames.empty()) {
        return false; // no pushed buffer — top-level EOF
    }

    Frame f = std::move(m_frames.back());
    m_frames.pop_back();

    if(f.expanding_macro) {
        f.expanding_macro->expansion_depth--;
    } else {
        // Returning from a `include — emit a level-2 marker (§22.12).
        if(emitting()) {
            m_driver.emit_line_marker(*m_output, f.saved_line, f.filename, 2);
            m_line_drift = 0;
        }
    }

    yypop_buffer_state();
    m_filename = f.filename;
    yylineno = f.saved_line;

    // We still have frames? Then there is another pushed buffer beneath.
    // Otherwise we are back to the top-level buffer (still scannable).
    return true;
}

} // namespace Parser
} // namespace Veriparse
