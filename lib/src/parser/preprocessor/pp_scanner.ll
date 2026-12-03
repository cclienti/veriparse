%{
// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
//
// Derived from IEEE Std 1800-2017 §22 and IEEE Std 1364-2005 §19.

#include <parser/preprocessor/pp_scanner.hpp>
#include <parser/preprocessor/pp_driver.hpp>
#include <veriparse/logger/logger.hpp>

#define YY_NO_UNISTD_H

%}

%option yyclass="Veriparse::Parser::PreprocessorScanner"
%option noyywrap
%option yylineno
%option c++

%x STRING
%x BLOCK_COMMENT
%x LINE_COMMENT
%x DEFINE_NAME
%x DEFINE_FORMALS
%x DEFINE_FORMAL_DEFAULT
%x DEFINE_FORMAL_DEFAULT_STRING
%x DEFINE_BODY_LEAD
%x DEFINE_BODY
%x DEFINE_BODY_STRING
%x UNDEF_NAME
%x INCLUDE_ARG
%x INCLUDE_TAIL
%x COND_NAME
%x SKIP_TO_EOL

ID  [a-zA-Z_][a-zA-Z0-9_$]*
/* White space inside a directive: blanks, tabs, form feeds (IEEE 1800-2017
 * §5.3), and the carriage return of a CRLF line end. */
DWS [ \t\f\r]

%%

	/* String literals at the top level (§5.9 / §22.5.1: no macro
	 * substitution inside ordinary strings). */
"\""              {emit("\""); BEGIN(STRING);}
<STRING>\\\"      {emit(yytext);}
<STRING>\\\\      {emit(yytext);}
<STRING>"\""      {emit("\""); BEGIN(INITIAL);}
<STRING>\n        {emit("\n");}
<STRING>.         {emit(yytext);}

	/* Block comment — pass through verbatim. */
"/*"              {emit("/*"); BEGIN(BLOCK_COMMENT);}
<BLOCK_COMMENT>"*/" {emit("*/"); BEGIN(INITIAL);}
<BLOCK_COMMENT>\n {emit("\n");}
<BLOCK_COMMENT>.  {emit(yytext);}

	/* Line comment — pass through verbatim. */
"//"              {emit("//"); BEGIN(LINE_COMMENT);}
<LINE_COMMENT>\n  {emit("\n"); BEGIN(INITIAL);}
<LINE_COMMENT>.   {emit(yytext);}

	/* `<ident> — directive keyword, defined macro, or unknown. */
"`"{ID}           {handle_backtick(yytext + 1);}

	/* `define NAME (§22.5.1). The lookahead /"(" picks the function-like
	 * form because §22.5.1 requires: "The left parenthesis shall follow
	 * the text macro name immediately, with no space in between." A
	 * whitespace between the name and '(' means object-like. */
<DEFINE_NAME>{DWS}+   {/* skip whitespace between `define and name */}
<DEFINE_NAME>{ID}/"(" {define_set_name_func(yytext); BEGIN(DEFINE_FORMALS);}
<DEFINE_NAME>{ID}     {define_set_name(yytext); BEGIN(DEFINE_BODY_LEAD);}
<DEFINE_NAME>\n       {emit_line_end(); m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                                 << ": `define with no macro name";
                       BEGIN(INITIAL);}
<DEFINE_NAME>.        {m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                                 << ": invalid character '" << yytext << "' after `define";
                       BEGIN(SKIP_TO_EOL);}

	/* Formal arg list of a function-like macro. §22.5.1: simple
	 * identifiers separated by commas, enclosed in parentheses. SV
	 * additionally allows `name = default_text` for each formal. */
<DEFINE_FORMALS>"("    {/* eat the opener */}
<DEFINE_FORMALS>{DWS}+ {/* skip */}
<DEFINE_FORMALS>{ID}   {define_add_formal(yytext);}
<DEFINE_FORMALS>"="    {if(!m_driver.get_sv_mode()) {
                          m_driver.note_error();
                          LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                                    << ": default macro argument values are SystemVerilog-only (§22.5.1)";
                          BEGIN(SKIP_TO_EOL);
                       } else {
                          define_mark_formal_default();
                          BEGIN(DEFINE_FORMAL_DEFAULT);
                       }}
<DEFINE_FORMALS>","    {/* next formal */}
<DEFINE_FORMALS>")"    {BEGIN(DEFINE_BODY_LEAD);}
<DEFINE_FORMALS>\n     {emit_line_end(); m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                                  << ": newline in `define formal-argument list";
                        BEGIN(INITIAL);}
<DEFINE_FORMALS>.      {m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                                  << ": invalid character '" << yytext
                                  << "' in `define formal-argument list";
                        BEGIN(SKIP_TO_EOL);}

	/* SV default-value text for the current formal (§22.5.1). Same
	 * matched-pair counting rule as actual arguments: comma or ')' at
	 * depth-0 ends the current default. */
<DEFINE_FORMAL_DEFAULT>"("  {define_append_default_char('('); default_inc_depth();}
<DEFINE_FORMAL_DEFAULT>"["  {define_append_default_char('['); default_inc_depth();}
<DEFINE_FORMAL_DEFAULT>"{"  {define_append_default_char('{'); default_inc_depth();}
<DEFINE_FORMAL_DEFAULT>")"  {if(default_depth() == 0) {
                                BEGIN(DEFINE_BODY_LEAD);
                             } else {
                                define_append_default_char(')'); default_dec_depth();
                             }}
<DEFINE_FORMAL_DEFAULT>"]"  {define_append_default_char(']'); default_dec_depth();}
<DEFINE_FORMAL_DEFAULT>"}"  {define_append_default_char('}'); default_dec_depth();}
<DEFINE_FORMAL_DEFAULT>","  {if(default_depth() == 0) {
                                BEGIN(DEFINE_FORMALS);
                             } else {
                                define_append_default_char(',');
                             }}
<DEFINE_FORMAL_DEFAULT>"\""             {define_append_default_char('"'); BEGIN(DEFINE_FORMAL_DEFAULT_STRING);}
<DEFINE_FORMAL_DEFAULT>\\[^ \t\r\n]+    {define_append_default(yytext);}
<DEFINE_FORMAL_DEFAULT>\n               {define_append_default_char('\n'); emit_line_end();}
<DEFINE_FORMAL_DEFAULT>.                {define_append_default_char(yytext[0]);}

<DEFINE_FORMAL_DEFAULT_STRING>\\\"  {define_append_default(yytext);}
<DEFINE_FORMAL_DEFAULT_STRING>\\\\  {define_append_default(yytext);}
<DEFINE_FORMAL_DEFAULT_STRING>"\""  {define_append_default_char('"'); BEGIN(DEFINE_FORMAL_DEFAULT);}
<DEFINE_FORMAL_DEFAULT_STRING>\n    {define_append_default_char('\n'); emit_line_end();}
<DEFINE_FORMAL_DEFAULT_STRING>.     {define_append_default_char(yytext[0]);}

	/* Strip whitespace and stripped // comments between the macro name
	 * and the actual body. The spec example "`define wordsize 8" sets
	 * the body to "8" (not " 8"), so the single conventional separator
	 * between name and body is not part of the body. */
<DEFINE_BODY_LEAD>{DWS}+      {/* skip leading whitespace before body */}
<DEFINE_BODY_LEAD>"//"[^\n]*  {/* §22.5.1: line comment stripped */}
<DEFINE_BODY_LEAD>\n          {define_finish(); emit_line_end(); BEGIN(INITIAL);}
<DEFINE_BODY_LEAD>.           {yyless(0); BEGIN(DEFINE_BODY);}

	/* `define body. §22.5.1:
	 *   - "\\<newline>" stored as <newline>, body collection continues
	 *   - // comment stripped from stored body
	 *   - first unescaped newline terminates the body
	 *   - strings inside the body are kept verbatim (sub-state) */
<DEFINE_BODY>\\\r?\n     {define_append_body_char('\n'); emit_line_end();}
<DEFINE_BODY>"//"[^\n]*  {/* §22.5.1: line comment stripped */}
<DEFINE_BODY>"\""        {define_append_body_char('"'); BEGIN(DEFINE_BODY_STRING);}
<DEFINE_BODY>\n          {define_finish(); emit_line_end(); BEGIN(INITIAL);}
<DEFINE_BODY>.           {define_append_body(yytext);}

	/* String literal inside a macro body — preserve all characters as
	 * body text so the //-stripping rule above never fires for // that
	 * happens to appear inside a literal string. */
<DEFINE_BODY_STRING>\\\"  {define_append_body(yytext);}
<DEFINE_BODY_STRING>\\\\  {define_append_body(yytext);}
<DEFINE_BODY_STRING>"\""  {define_append_body_char('"'); BEGIN(DEFINE_BODY);}
<DEFINE_BODY_STRING>\n    {m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                                     << ": unterminated string in macro body";
                           define_finish(); emit_line_end(); BEGIN(INITIAL);}
<DEFINE_BODY_STRING>.     {define_append_body(yytext);}

	/* `undef NAME (§22.5.2) */
<UNDEF_NAME>{DWS}+  {/* skip */}
<UNDEF_NAME>{ID}    {undef_apply(yytext); BEGIN(SKIP_TO_EOL);}
<UNDEF_NAME>\n      {emit_line_end(); m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                               << ": `undef with no macro name";
                     BEGIN(INITIAL);}
<UNDEF_NAME>.       {m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                               << ": invalid character '" << yytext << "' after `undef";
                     BEGIN(SKIP_TO_EOL);}

	/* `include arg (§22.4). Quoted form always allowed; angle-bracket
	 * form (SV-only) is gated by include_open. We capture the literal
	 * argument here, then in INCLUDE_TAIL consume the rest of the
	 * include line on the ORIGINAL buffer before pushing the new
	 * buffer — otherwise the start condition would apply to the
	 * pushed buffer and swallow its first line. */
<INCLUDE_ARG>{DWS}+            {/* skip */}
<INCLUDE_ARG>"\""[^"\n]*"\""   {m_pending_name = yytext; BEGIN(INCLUDE_TAIL);}
<INCLUDE_ARG>"<"[^>\n]*">"     {m_pending_name = yytext; BEGIN(INCLUDE_TAIL);}
<INCLUDE_ARG>"`"{ID}           {include_expand_macro(yytext + 1);}
<INCLUDE_ARG>\n                {emit_line_end(); m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                                          << ": missing `include argument";
                                BEGIN(INITIAL);}
<INCLUDE_ARG>.                 {m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                                          << ": invalid character '" << yytext
                                          << "' after `include";
                                BEGIN(SKIP_TO_EOL);}

<INCLUDE_TAIL>{DWS}+           {/* §22.4: only whitespace/comment allowed */}
<INCLUDE_TAIL>"//"[^\n]*       {/* trailing line comment is allowed */}
<INCLUDE_TAIL>\n               {const std::string arg = m_pending_name;
                                m_pending_name.clear();
                                BEGIN(INITIAL);
                                const auto depth = m_frames.size();
                                include_open(arg.c_str());
                                if(m_frames.size() == depth) {
                                    emit_line_end();
                                }}
<INCLUDE_TAIL>.                {m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                                          << ": unexpected text after `include argument";
                                m_pending_name.clear();
                                BEGIN(SKIP_TO_EOL);}

	/* `ifdef NAME / `ifndef NAME / `elsif NAME (§22.6) */
<COND_NAME>{DWS}+  {/* skip */}
<COND_NAME>{ID}    {cond_apply_name(yytext); BEGIN(INITIAL);}
<COND_NAME>\n      {emit_line_end(); m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                              << ": missing macro name after `ifdef/`ifndef/`elsif";
                    BEGIN(INITIAL);}
<COND_NAME>.       {m_driver.note_error(); LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line()
                              << ": invalid character '" << yytext
                              << "' after `ifdef/`ifndef/`elsif";
                    BEGIN(SKIP_TO_EOL);}

	/* Skip the rest of a directive line (used in inactive `ifdef
	 * branches, after error recovery, and after directives whose
	 * trailing args we want to discard). */
<SKIP_TO_EOL>\\\r?\n {emit_line_end(); /* line continuation, keep skipping */}
<SKIP_TO_EOL>\n    {emit_line_end(); BEGIN(INITIAL);}
<SKIP_TO_EOL>.     {/* discard */}

	/* Function-like macro calls (regular and `include arguments) no
	 * longer have dedicated start conditions: handle_backtick /
	 * include_expand_macro pull the '(...)' from the live input with
	 * yyinput() and split it with the shared scan_actuals grammar (see
	 * expand_macro_call in pp_scanner_impl.cpp). */

	/* End of input on any buffer — pop if there is a pushed buffer,
	 * terminate otherwise. The end of a file also ends its last line:
	 * a directive still open there is completed or reported, never
	 * carried into the file that included it. */
<*><<EOF>>         {if(at_file_end() && finish_directive_at_eof(YY_START)) {
                        /* the pending `include pushed its file */
                    } else if(!on_eof()) {
                        yyterminate();
                    }}

	/* Default pass-through. */
\n                 {emit("\n");}
.                  {emit(yytext);}

%%

// State-entry helpers exposed in pp_scanner.hpp. Defined here so the
// %x start-condition constants are visible.

namespace Veriparse {
namespace Parser {

bool PreprocessorScanner::at_file_end() const
{
    return m_frames.empty() || !m_frames.back().expanding_macro;
}

void PreprocessorScanner::error_at_eof(const char *what)
{
    m_driver.note_error();
    LOG_ERROR << "file \"" << get_filename() << "\", line " << source_line() << ": " << what
              << " at end of file";
}

bool PreprocessorScanner::finish_directive_at_eof(int state)
{
    BEGIN(INITIAL);
    switch(state) {
    case INCLUDE_TAIL: {
        const std::string arg = m_pending_name;
        m_pending_name.clear();
        const auto depth = m_frames.size();
        include_open(arg.c_str());
        return m_frames.size() > depth;
    }
    case DEFINE_BODY_LEAD:
    case DEFINE_BODY:
        define_finish();
        return false;
    case DEFINE_BODY_STRING:
        error_at_eof("unterminated string in macro body");
        define_finish();
        return false;
    case DEFINE_NAME:
        error_at_eof("`define with no macro name");
        return false;
    case DEFINE_FORMALS:
    case DEFINE_FORMAL_DEFAULT:
    case DEFINE_FORMAL_DEFAULT_STRING:
        error_at_eof("unterminated `define formal-argument list");
        return false;
    case UNDEF_NAME:
        error_at_eof("`undef with no macro name");
        return false;
    case INCLUDE_ARG:
        error_at_eof("missing `include argument");
        return false;
    case COND_NAME:
        error_at_eof("missing macro name after `ifdef/`ifndef/`elsif");
        return false;
    case STRING:
        error_at_eof("unterminated string");
        return false;
    case BLOCK_COMMENT:
        error_at_eof("unterminated block comment");
        return false;
    default:
        // INITIAL, a line comment, the rest of a skipped line: the line
        // simply ends with the file.
        return false;
    }
}

void PreprocessorScanner::begin_initial()                       {BEGIN(INITIAL);}
void PreprocessorScanner::begin_define_name()                   {BEGIN(DEFINE_NAME);}
void PreprocessorScanner::begin_define_formals()                {BEGIN(DEFINE_FORMALS);}
void PreprocessorScanner::begin_define_formal_default()         {BEGIN(DEFINE_FORMAL_DEFAULT);}
void PreprocessorScanner::begin_define_formal_default_string()  {BEGIN(DEFINE_FORMAL_DEFAULT_STRING);}
void PreprocessorScanner::begin_undef_name()                    {BEGIN(UNDEF_NAME);}
void PreprocessorScanner::begin_include_arg()                   {BEGIN(INCLUDE_ARG);}
void PreprocessorScanner::begin_cond_name()                     {BEGIN(COND_NAME);}
void PreprocessorScanner::begin_skip_to_eol()                   {BEGIN(SKIP_TO_EOL);}

}
}
