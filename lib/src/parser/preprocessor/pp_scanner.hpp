// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
//
// Derived from IEEE Std 1800-2017 §22 and IEEE Std 1364-2005 §19.
#ifndef VERIPARSE_PREPROCESSOR_SCANNER_HPP
#define VERIPARSE_PREPROCESSOR_SCANNER_HPP

// The yyFlexLexer macro trick (same pattern as verilog_scanner.hpp) lets
// us host multiple Flex-generated scanners in the same library. Paired
// with -P Preprocessor in the build to namespace the runtime symbols.
#ifndef yyFlexLexerOnce
#undef yyFlexLexer
#define yyFlexLexer PreprocessorFlexLexer
#include <FlexLexer.h>
#endif

#include <parser/preprocessor/pp_macro.hpp>

#include <iostream>
#include <memory>
#include <string>
#include <vector>

// Forward-declare the Flex per-buffer state. FlexLexer.h's definition
// of YY_BUFFER_STATE / yy_buffer_state can vary between Flex versions,
// so we rely on the struct name only.
struct yy_buffer_state;

namespace Veriparse
{
namespace Parser
{

class PreprocessorDriver;

class PreprocessorScanner : public yyFlexLexer
{
public:
    PreprocessorScanner(std::istream *in, std::ostream *out, const std::string &filename,
                        PreprocessorDriver &driver);

    ~PreprocessorScanner() override;

    using yyFlexLexer::yylex;
    int yylex() override;

    const std::string &get_filename() const { return m_filename; }
    int get_line() const { return yylineno; }

    /// True iff the conditional stack lets us emit.
    bool emitting() const;

    // --- helpers called from Flex rule actions ---

    /// Emit text to the output, gated on emitting(). The output keeps the
    /// source line numbers: in a skipped region the newlines of the text
    /// are still written; the lines a macro expansion adds or a multi-line
    /// macro call removes are made up by a `line marker at the next source
    /// newline (§22.12).
    void emit(const char *text);
    void emit(const std::string &text);

    /// Write the end of a source line that a directive consumed (a
    /// `define, an `undef, a skipped line), whether emitting or not, so
    /// that the lines after it keep their numbers. Nothing inside a macro
    /// expansion, whose text stays on one output line.
    void emit_line_end(int count = 1);

    /// The source line diagnostics refer to: inside a macro expansion, the
    /// line of the outermost macro use in the file, not a line of the
    /// expansion text.
    int source_line() const;

    /// Dispatch on a `<ident> seen in INITIAL state. May change start
    /// condition (for multi-line directives) or push a new buffer
    /// (for macro expansion).
    void handle_backtick(const char *name_after_tick);

    // Body collection (DEFINE_NAME/DEFINE_BODY rules).
    void define_set_name(const char *name)
    {
        m_pending_name = name;
        m_pending_line = yylineno;
        m_pending_has_args = false;
        m_pending_formals.clear();
    }
    void define_set_name_func(const char *name)
    {
        m_pending_name = name;
        m_pending_line = yylineno;
        m_pending_has_args = true;
        m_pending_formals.clear();
    }
    void define_add_formal(const char *name)
    {
        Formal f;
        f.name = name;
        m_pending_formals.push_back(std::move(f));
    }
    void define_mark_formal_default()
    {
        if(!m_pending_formals.empty()) {
            m_pending_formals.back().has_default = true;
        }
        m_pending_default_depth = 0;
    }
    void define_append_default(const char *text)
    {
        if(!m_pending_formals.empty()) {
            m_pending_formals.back().default_text.append(text);
        }
    }
    void define_append_default_char(char c)
    {
        if(!m_pending_formals.empty()) {
            m_pending_formals.back().default_text.push_back(c);
        }
    }
    int default_depth() const { return m_pending_default_depth; }
    void default_inc_depth() { ++m_pending_default_depth; }
    void default_dec_depth() { --m_pending_default_depth; }

    void define_append_body(const char *text) { m_pending_body += text; }
    void define_append_body_char(char c) { m_pending_body += c; }
    void define_finish();

    // `undef NAME (UNDEF_NAME rule).
    void undef_apply(const char *name);

    // `include arg (INCLUDE_ARG rule).
    void include_open(const char *quoted_or_angled);
    /// Object-like macro use inside an `include argument (§22.5.1).
    /// Pushes the macro expansion onto the buffer stack so the
    /// subsequent INCLUDE_ARG rules match the expanded "..." literal.
    void include_expand_macro(const char *name_after_tick);

    // `ifdef/`ifndef/`elsif NAME (COND_NAME rule).
    void cond_set_kind_ifdef() { m_pending_cond_kind = CondKind::Ifdef; }
    void cond_set_kind_ifndef() { m_pending_cond_kind = CondKind::Ifndef; }
    void cond_set_kind_elsif() { m_pending_cond_kind = CondKind::Elsif; }
    void cond_apply_name(const char *name);

    // `else / `endif (no arg).
    void cond_apply_else();
    void cond_apply_endif();

    /// `<<EOF>>` handler — pop a pushed buffer if any. Returns true if
    /// scanning should continue (there is still a buffer to read from).
    bool on_eof();

    /// True when the buffer that ended is a file, not a macro expansion.
    bool at_file_end() const;

    /// End of a file in start condition @p state: completes the directive
    /// left open on its last line (a `define body, a pending `include) or
    /// reports it, and returns to INITIAL so the including file does not
    /// inherit it. Returns true when a pending `include pushed its file.
    bool finish_directive_at_eof(int state);

    /// Report @p what, a construct the end of the file left open.
    void error_at_eof(const char *what);

    // State-entry helpers. Defined in pp_scanner.ll's user-code section
    // where the Flex %x state constants are visible. Called from
    // directive handlers in pp_scanner_impl.cpp.
    void begin_initial();
    void begin_define_name();
    void begin_define_formals();
    void begin_define_formal_default();
    void begin_define_formal_default_string();
    void begin_undef_name();
    void begin_include_arg();
    void begin_cond_name();
    void begin_skip_to_eol();

private:
    /// Collect a function-like macro call's '(...)' from the live input
    /// (via yyinput()) and expand it, pushing the result onto the buffer
    /// stack. `from_include` routes the expansion back through INCLUDE_ARG
    /// and drops the directive line on error (§22.5.1 last paragraph).
    void expand_macro_call(Macro *m, bool from_include);
    void expand_macro_call_impl(Macro *m, bool from_include);

    /// Write @p n bytes of @p data, applying the line rules of emit().
    void write_text(const char *data, size_t n);

    enum class CondKind
    {
        Ifdef,
        Ifndef,
        Elsif
    };

    struct Frame
    {
        struct yy_buffer_state *buffer;
        std::unique_ptr<std::istream> owned_stream;
        std::string filename;
        int saved_line;
        Macro *expanding_macro;
    };

    void push_buffer(std::unique_ptr<std::istream> stream, const std::string &filename,
                     Macro *macro_or_null);

    PreprocessorDriver &m_driver;
    std::ostream *m_output;
    std::string m_filename;
    std::vector<Frame> m_frames;
    /// Newlines read from a file buffer while collecting a macro call.
    int m_consumed_newlines{0};
    /// Output lines minus source lines since the last `line marker: the
    /// newlines macro expansions wrote, less those multi-line calls read.
    int m_line_drift{0};

    // Pending state for multi-token directives.
    std::string m_pending_name;
    int m_pending_line{0}; ///< line of the `define, where the name is
    std::string m_pending_body;
    std::vector<Formal> m_pending_formals;
    bool m_pending_has_args{false};
    int m_pending_default_depth{0}; ///< bracket depth inside a default value
    CondKind m_pending_cond_kind{CondKind::Ifdef};
};

} // namespace Parser
} // namespace Veriparse

#endif
