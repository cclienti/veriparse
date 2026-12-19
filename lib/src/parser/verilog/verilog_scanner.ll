%{
#include <string>
#include <cstdlib>

/* Implementation of yyFlexScanner */
#include <parser/verilog/verilog_scanner.hpp>
#include <veriparse/misc/string_utils.hpp>
#include <veriparse/logger/logger.hpp>
#undef  YY_DECL
#define YY_DECL int Veriparse::Parser::VerilogScanner::yylex(Veriparse::Parser::VerilogParser::semantic_type * const lval, \
                                                             Veriparse::Parser::VerilogParser::location_type *loc)

/* typedef to make the returns for the tokens shorter */
using token = Veriparse::Parser::VerilogParser::token;

/* msvc2010 requires that we exclude this header file. */
#define YY_NO_UNISTD_H

/* update location on matching */
#define YY_USER_ACTION loc->step(); loc->columns(yyleng);

%}

%option yyclass="Veriparse::Parser::VerilogScanner"
%option noyywrap
%option c++
%option nodefault

%x VPP_LINE
%x VPP_TIMESCALE
%x VPP_DEFAULT_NETTYPE

%x STRING
%x SYNTHESIS_TRANSLATE_OFF1
%x SYNTHESIS_TRANSLATE_OFF2
%x COMMENT

%%

%{          /** Code executed at the beginning of yylex **/
// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
   yylval = lval;
%}

	/**************************************************
	 * Keywords
	 **************************************************/

"module"      {m_design_timescale = m_timescale; return token::TK_MODULE;}
"endmodule"   {snapshot_element(); return token::TK_ENDMODULE;}
"begin"       {return token::TK_BEGIN;}
"end"         {return token::TK_END;}
"generate"    {return token::TK_GENERATE;}
"endgenerate" {return token::TK_ENDGENERATE;}
"genvar"      {return token::TK_GENVAR;}
"function"    {return token::TK_FUNCTION;}
"endfunction" {return token::TK_ENDFUNCTION;}
"task"        {return token::TK_TASK;}
"endtask"     {return token::TK_ENDTASK;}
"input"       {return token::TK_INPUT;}
"inout"       {return token::TK_INOUT;}
"output"      {return token::TK_OUTPUT;}
"tri"         {return token::TK_TRI;}
"reg"         {return token::TK_REG;}
"wire"        {return token::TK_WIRE;}
"integer"     {return token::TK_INTEGER;}
"real"        {return token::TK_REAL;}
"signed"      {return token::TK_SIGNED;}
"unsigned"    {return token::TK_UNSIGNED;}
"parameter"   {return token::TK_PARAMETER;}
"localparam"  {return token::TK_LOCALPARAM;}
"supply0"     {return token::TK_SUPPLY0;}
"supply1"     {return token::TK_SUPPLY1;}
"automatic"   {return token::TK_AUTOMATIC;}
"assign"      {return token::TK_ASSIGN;}
"defparam"    {return token::TK_DEFPARAM;}
"always"      {return token::TK_ALWAYS;}
"or"          {return token::TK_SENS_OR;}
"posedge"     {return token::TK_POSEDGE;}
"negedge"     {return token::TK_NEGEDGE;}
"initial"     {return token::TK_INITIAL;}
"if"          {return token::TK_IF;}
"else"        {return token::TK_ELSE;}
"repeat"      {return token::TK_REPEAT;}
"for"         {return token::TK_FOR;}
"while"       {return token::TK_WHILE;}
"case"        {return token::TK_CASE;}
"casex"       {return token::TK_CASEX;}
"casez"       {return token::TK_CASEZ;}
"endcase"     {return token::TK_ENDCASE;}
"default"     {return token::TK_DEFAULT;}
"wait"        {return token::TK_WAIT;}
"forever"     {return token::TK_FOREVER;}
"disable"     {return token::TK_DISABLE;}
"fork"        {return token::TK_FORK;}
"join"        {return token::TK_JOIN;}

	/**************************************************
	 * SystemVerilog Keywords (gated on sv_mode)
	 **************************************************/

"always_ff"   {
                  if(m_sv_mode) return token::TK_ALWAYS_FF;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"iff"         {
                  if(m_sv_mode) return token::TK_IFF;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"ref"         {
                  if(m_sv_mode) return token::TK_REF;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"always_comb" {
                  if(m_sv_mode) return token::TK_ALWAYS_COMB;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"always_latch" {
                  if(m_sv_mode) return token::TK_ALWAYS_LATCH;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"logic"       {
                  if(m_sv_mode) return token::TK_LOGIC;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"int"         {
                  if(m_sv_mode) return token::TK_INT;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"var"         {
                  if(m_sv_mode) return token::TK_VAR;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"const"       {
                  if(m_sv_mode) return token::TK_CONST;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"bit"         {
                  if(m_sv_mode) return token::TK_BIT;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"byte"        {
                  if(m_sv_mode) return token::TK_BYTE;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"shortint"    {
                  if(m_sv_mode) return token::TK_SHORTINT;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"longint"     {
                  if(m_sv_mode) return token::TK_LONGINT;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"shortreal"   {
                  if(m_sv_mode) return token::TK_SHORTREAL;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"realtime"    {
                  if(m_sv_mode) return token::TK_REALTIME;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"unique"      {
                  if(m_sv_mode) return token::TK_UNIQUE;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"priority"    {
                  if(m_sv_mode) return token::TK_PRIORITY;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"void"        {
                  if(m_sv_mode) return token::TK_VOID;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"return"      {
                  if(m_sv_mode) return token::TK_RETURN;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"assert"      {
                  if(m_sv_mode) return token::TK_ASSERT;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"assume"      {
                  if(m_sv_mode) return token::TK_ASSUME;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"cover"       {
                  if(m_sv_mode) return token::TK_COVER;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"final"       {
                  if(m_sv_mode) return token::TK_FINAL;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"do"          {
                  if(m_sv_mode) return token::TK_DO;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"break"       {
                  if(m_sv_mode) return token::TK_BREAK;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"continue"    {
                  if(m_sv_mode) return token::TK_CONTINUE;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"type"        {
                  if(m_sv_mode) return token::TK_TYPE;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"typedef"     {
                  if(m_sv_mode) return token::TK_TYPEDEF;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"enum"        {
                  if(m_sv_mode) return token::TK_ENUM;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"struct"      {
                  if(m_sv_mode) return token::TK_STRUCT;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"union"       {
                  if(m_sv_mode) return token::TK_UNION;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"packed"      {
                  if(m_sv_mode) return token::TK_PACKED;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"package"     {
                  if(m_sv_mode) return token::TK_PACKAGE;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"endpackage"  {
                  if(m_sv_mode) return token::TK_ENDPACKAGE;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"import"      {
                  if(m_sv_mode) return token::TK_IMPORT;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"export"      {
                  if(m_sv_mode) return token::TK_EXPORT;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"static"      {
                  if(m_sv_mode) return token::TK_STATIC;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"interface"   {
                  if(m_sv_mode) {
                      m_design_timescale = m_timescale;
                      return token::TK_INTERFACE;
                  }
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"endinterface" {
                  if(m_sv_mode) {
                      snapshot_element();
                      return token::TK_ENDINTERFACE;
                  }
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"modport"     {
                  if(m_sv_mode) return token::TK_MODPORT;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }
"virtual"     {
                  if(m_sv_mode) return token::TK_VIRTUAL;
                  yylval->build<std::string>(yytext);
                  return token::TK_IDENTIFIER;
              }


	/**************************************************
	 * Operators
	 **************************************************/

"\(\*" {return token::TK_LATTR;}
"\*\)" {return token::TK_RATTR;}

"\|\|" {return token::TK_LOR;}
"\&\&" {return token::TK_LAND;}

"~\|"  {return token::TK_NOR;}
"~\&"  {return token::TK_NAND;}
"~\^"  {return token::TK_XNOR;}
"\|"   {return token::TK_OR;}
"\&"   {return token::TK_AND;}
"\^"   {return token::TK_XOR;}
"!"    {return token::TK_LNOT;}
"~"    {return token::TK_NOT;}

	/* SystemVerilog assignment operators (IEEE 1800-2017 11.4.1) and
	   increment/decrement (11.4.2), single tokens by maximal munch
	   (ADR-0013). In Verilog mode each falls back to the 1364
	   tokenization, so `a++b` still lexes as `a + (+b)` there. */
"\+="   { if(m_sv_mode) return token::TK_PLUS_EQ;    yyless(1); return token::TK_PLUS; }
"-="    { if(m_sv_mode) return token::TK_MINUS_EQ;   yyless(1); return token::TK_MINUS; }
"\*="   { if(m_sv_mode) return token::TK_TIMES_EQ;   yyless(1); return token::TK_TIMES; }
"/="    { if(m_sv_mode) return token::TK_DIVIDE_EQ;  yyless(1); return token::TK_DIVIDE; }
"%="    { if(m_sv_mode) return token::TK_MOD_EQ;     yyless(1); return token::TK_MOD; }
"\&="   { if(m_sv_mode) return token::TK_AND_EQ;     yyless(1); return token::TK_AND; }
"\|="   { if(m_sv_mode) return token::TK_OR_EQ;      yyless(1); return token::TK_OR; }
"\^="   { if(m_sv_mode) return token::TK_XOR_EQ;     yyless(1); return token::TK_XOR; }
"<<<="  { if(m_sv_mode) return token::TK_LSHIFTA_EQ; yyless(3); return token::TK_LSHIFTA; }
">>>="  { if(m_sv_mode) return token::TK_RSHIFTA_EQ; yyless(3); return token::TK_RSHIFTA; }
"<<="   { if(m_sv_mode) return token::TK_LSHIFT_EQ;  yyless(2); return token::TK_LSHIFT; }
">>="   { if(m_sv_mode) return token::TK_RSHIFT_EQ;  yyless(2); return token::TK_RSHIFT; }
"\+\+"  { if(m_sv_mode) return token::TK_INCR;       yyless(1); return token::TK_PLUS; }
"--"    { if(m_sv_mode) return token::TK_DECR;       yyless(1); return token::TK_MINUS; }

"<<<"  {return token::TK_LSHIFTA;}
">>>"  {return token::TK_RSHIFTA;}
"<<"   {return token::TK_LSHIFT;}
">>"   {return token::TK_RSHIFT;}

"==="  {return token::TK_EQL;}
"!=="  {return token::TK_NEL;}
"=="   {return token::TK_EQ;}
"!="   {return token::TK_NE;}

"<="   {return token::TK_LE;}
">="   {return token::TK_GE;}
"<"    {return token::TK_LT;}
">"    {return token::TK_GT;}

"\*\*" {return token::TK_POWER;}
"\+"   {return token::TK_PLUS;}
"-"    {return token::TK_MINUS;}
"\*"   {return token::TK_TIMES;}
"/"    {return token::TK_DIVIDE;}
"%"    {return token::TK_MOD;}

"\?"   {return token::TK_COND;}
"="    {return token::TK_EQUALS;}

"\+:"  {return token::TK_PLUSCOLON;}
"-:"   {return token::TK_MINUSCOLON;}

"@"    {return token::TK_AT;}
","    {return token::TK_COMMA;}
";"    {return token::TK_SEMICOLON;}
"::"   {return token::TK_COLONCOLON;}
":"    {return token::TK_COLON;}
"\."   {return token::TK_DOT;}

"\("   {return token::TK_LPARENTHESIS;}
"\)"   {return token::TK_RPARENTHESIS;}
"\["   {return token::TK_LBRACKET;}
"\]"   {return token::TK_RBRACKET;}
"'\{"  {return token::TK_TICK_LBRACE;}  /* SystemVerilog assignment pattern '{ */
"'\("  {return token::TK_TICK_LPAREN;}  /* SystemVerilog cast  type'( ... )  */
"\{"   {return token::TK_LBRACE;}
"\}"   {return token::TK_RBRACE;}

"\#"   {return token::TK_DELAY;}

	/* $unit (compilation-unit scope) as one token, so $unit:: does not clash
	   with a $-system call. Trailing context keeps the word boundary; outside
	   SV mode, fall back to '$' + 'unit'. */
"$unit"/[^a-zA-Z0-9_$] {
                  if(m_sv_mode) return token::TK_DOLLAR_UNIT;
                  yyless(1);
                  return token::TK_DOLLAR;
              }
"\$"   {return token::TK_DOLLAR;}


	/**************************************************
	 * Integer number
	 **************************************************/

[0-9][0-9_]* {
   yylval->build<std::string>(yytext);
	return token::TK_INTNUMBER;
}

[0-9]*[ \t]*\'s?[bodhBODH][ \t]*[0-9a-fA-FzxZX?_]+ {
   yylval->build<std::string>(yytext);
	return token::TK_INTNUMBER;
}

	/* Unbased unsized literal (IEEE 1800-2017 §5.7.1, A.8.7): no white space
	   after the apostrophe. Not a Verilog-1364 number, where the apostrophe
	   is reported like any other character no rule matches. */
\'[01xXzZ] {
   if(m_sv_mode) {
      yylval->build<std::string>(yytext + 1);
      return token::TK_UNBASED_UNSIZED;
   }
   report_unexpected(yytext[0], loc->begin.line);
   yyless(1);
}

	/**************************************************
	 * Float number
	 **************************************************/

[0-9][0-9_]*\.[0-9][0-9_]*([eE][-+]?[0-9_]+)? {
   yylval->build<std::string>(yytext);
	return token::TK_FLOATNUMBER;
}

[0-9][0-9_]*[eE][-+]?[0-9_]+ {
   yylval->build<std::string>(yytext);
	return token::TK_FLOATNUMBER;
}

	/**************************************************
	 * Identifier
	 **************************************************/

[a-zA-Z_][a-zA-Z0-9_$]* {
   yylval->build<std::string>(yytext);
	return token::TK_IDENTIFIER;
}

\\[^ \t\r\n\f]+ {
   yylval->build<std::string>(yytext);
	return token::TK_IDENTIFIER;
}


	/**************************************************
	 * String
	 **************************************************/

\"            {BEGIN(STRING);}
<STRING>\\\\  {yymore();}
<STRING>\\\"  {yymore();}
<STRING>\n    {LOG_WARNING << "in file \"" << m_filename
                           << "\", line " << loc->begin.line
                           << ": line return in the string";
               loc->lines();
               yymore();}
<STRING>\"    {BEGIN(INITIAL);
               yytext[strlen(yytext)-1] = 0;
               yylval->build<std::string>(yytext);
               return token::TK_STRING;}
<STRING>.     {yymore();}


	/**************************************************
	 * Preprocessor: line
	 **************************************************/

`line                    {BEGIN(VPP_LINE); m_vpp_queue.clear();}

<VPP_LINE>[0-9][0-9_]*   {m_vpp_queue.push_back(yytext);}

<VPP_LINE>[^ \t\r\n]+    {std::string id(yytext);
                          if (id.front() == '"') id.erase(0, 1);
                          if (id.back() == '"') id.pop_back();
                          m_vpp_queue.push_back(id);}

<VPP_LINE>\n             {BEGIN(INITIAL);
                          if (m_vpp_queue.size() >= 2) {
                              int line = atoi(m_vpp_queue[0].c_str());
                              loc->initialize(nullptr, line, 0);
                              m_filename = m_vpp_queue[1];
                          }}

<VPP_LINE>.


	/**************************************************
	 * Preprocessor: timescale
	 **************************************************/

`timescale               {BEGIN(VPP_TIMESCALE); m_vpp_queue.clear();}

<VPP_TIMESCALE>"//"[^\r\n]*  /* trailing line comment: ignore, not a value */

	/* A block comment is whitespace (§5.4), wherever it sits on the line. */
<VPP_TIMESCALE>"/*"([^*]|"*"+[^*/])*"*"+"/"  {for (int i = 0; i < yyleng; ++i) {
                                                  if (yytext[i] == '\n') loc->lines();
                                              }}

<VPP_TIMESCALE>[^ \t\r\n/]+|"/"  {m_vpp_queue.push_back(yytext);}

<VPP_TIMESCALE>\n        {BEGIN(INITIAL);
                          check_timescale(loc->begin.line);
                          loc->lines();}

<VPP_TIMESCALE><<EOF>>   {BEGIN(INITIAL);
                          check_timescale(loc->begin.line);
                          yyterminate();}

<VPP_TIMESCALE>.


	/**************************************************
	 * Preprocessor: resetall
	 **************************************************/

	/* IEEE 1800-2017 §22.3: every directive this scanner keeps state for
	   returns to its default. The preprocessor forwards it after leaving
	   its macro table alone, which §22.3 also requires. */
`resetall                {m_default_nettype = AST::Module::Default_nettypeEnum::WIRE;
                          m_timescale.clear();}


	/**************************************************
	 * Preprocessor: default_nettype
	 **************************************************/

`default_nettype                    {BEGIN(VPP_DEFAULT_NETTYPE); m_vpp_queue.clear();}

<VPP_DEFAULT_NETTYPE>"//"[^\r\n]*    /* trailing line comment: ignore, not a value */

<VPP_DEFAULT_NETTYPE>[^ \t\r\n]+    {std::string nt(yytext);
                                     m_vpp_queue.push_back(nt);
                                     if (m_vpp_queue.size() > 1) {
                                         LOG_ERROR << "file \"" << m_filename << "\", line " << loc->begin.line
                                                   << ", cannot define multiple default_nettype in the same directive";
                                         m_lexer_error = true;
                                     }
                                     // IEEE 1364-2005 §19.2 default_nettype values (the net types) + none.
                                     // reg/integer/real are NOT net types: they fall through to the error
                                     // below (the old INTEGER/REAL/REG enum was dropped, ADR-0001 §9.6).
                                     if (nt == "wire")         m_default_nettype = AST::Module::Default_nettypeEnum::WIRE;
                                     else if (nt == "tri")     m_default_nettype = AST::Module::Default_nettypeEnum::TRI;
                                     else if (nt == "tri0")    m_default_nettype = AST::Module::Default_nettypeEnum::TRI0;
                                     else if (nt == "tri1")    m_default_nettype = AST::Module::Default_nettypeEnum::TRI1;
                                     else if (nt == "triand")  m_default_nettype = AST::Module::Default_nettypeEnum::TRIAND;
                                     else if (nt == "trior")   m_default_nettype = AST::Module::Default_nettypeEnum::TRIOR;
                                     else if (nt == "trireg")  m_default_nettype = AST::Module::Default_nettypeEnum::TRIREG;
                                     else if (nt == "wand")    m_default_nettype = AST::Module::Default_nettypeEnum::WAND;
                                     else if (nt == "wor")     m_default_nettype = AST::Module::Default_nettypeEnum::WOR;
                                     else if (nt == "uwire")   m_default_nettype = AST::Module::Default_nettypeEnum::UWIRE;
                                     else if (nt == "supply0") m_default_nettype = AST::Module::Default_nettypeEnum::SUPPLY0;
                                     else if (nt == "supply1") m_default_nettype = AST::Module::Default_nettypeEnum::SUPPLY1;
                                     else if (nt == "none")    m_default_nettype = AST::Module::Default_nettypeEnum::NONE;
                                     else {
                                         LOG_ERROR << "file \"" << m_filename << "\", line " << loc->begin.line
                                                   << ", invalid default_nettype value: " << nt;
                                         m_lexer_error = true;
                                     }}

<VPP_DEFAULT_NETTYPE>\n             {BEGIN(INITIAL);
                                     loc->lines();}

<VPP_DEFAULT_NETTYPE>.


	/**************************************************
	 * Interpreted comments
	 **************************************************/

"/*"[ \t]*(synopsys|synthesis)[ \t]*translate_off[ \t]*"*/"                            {BEGIN(SYNTHESIS_TRANSLATE_OFF1);}
<SYNTHESIS_TRANSLATE_OFF1>\n                                                           {loc->lines();}
<SYNTHESIS_TRANSLATE_OFF1>.
<SYNTHESIS_TRANSLATE_OFF1>"/*"[ \t]*(synopsys|synthesis)[ \t]*"translate_on"[ \t]*"*/" {BEGIN(INITIAL);}


"//"[ \t]*(synopsys|synthesis)[ \t]*translate_off                                      {BEGIN(SYNTHESIS_TRANSLATE_OFF2);}
<SYNTHESIS_TRANSLATE_OFF2>\n                                                           {loc->lines();}
<SYNTHESIS_TRANSLATE_OFF2>.
<SYNTHESIS_TRANSLATE_OFF2>"//"[ \t]*(synopsys|synthesis)[ \t]*"translate_on"           {BEGIN(INITIAL);}


	/**************************************************
	 * Comments
	 **************************************************/

"//"[^\r\n]*

"/*"          {BEGIN(COMMENT);}
<COMMENT>\n   {loc->lines();}
<COMMENT>.
<COMMENT>"*/" {BEGIN(INITIAL);}


	/**************************************************
	 * Whitespaces
	 **************************************************/

	/* White space: blanks, tabs, newlines and form feeds (IEEE 1800-2017
	   §5.3, IEEE 1364-2005 §3.2). */
(\\)?[ \t\r\f]  /* remove whitespaces */

(\\)?\n       {loc->lines();}


	/**************************************************
	 * Anything else
	 **************************************************/

	/* A character no rule above matches is reported and fails the parse,
	   instead of being echoed to stdout and dropped by flex's default rule
	   (disabled: nodefault). */
.             {report_unexpected(yytext[0], loc->begin.line);}


%%
