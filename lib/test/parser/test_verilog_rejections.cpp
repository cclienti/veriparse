// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti

// Parse-rejection tests. The parser's fatal-error path (VerilogParser::error)
// reports and calls exit(1), so a rejected input kills the process — these
// tests pin the rejections with gtest death tests: the parse runs in a child
// process and both the exit code and the diagnostic text are asserted.
// Accepted-input companions run in-process and assert a clean parse.

#include <veriparse/parser/verilog.hpp>
#include <veriparse/logger/logger.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <string>

using namespace Veriparse;

namespace
{

// Parse from a real file: the parser's diagnostic formatter re-opens the
// source by name to quote the offending lines, so a stream parse would
// lose the message the death tests match on.
int parse_mode(bool sv_mode, const std::string &text)
{
    Logger::remove_all_sinks();
    Logger::add_stderr_sink();
    const ::testing::TestInfo *const info = ::testing::UnitTest::GetInstance()->current_test_info();
    const std::string filename = std::string(info->name()) + "_rejection.sv";
    std::ofstream(filename) << text;
    Parser::Verilog verilog;
    verilog.set_sv_mode(sv_mode);
    const int ret = verilog.parse(filename);
    if(ret == 0 && !verilog.get_source()) {
        return 1;
    }
    return ret;
}

int parse_sv(const std::string &text) { return parse_mode(true, text); }

int parse_verilog(const std::string &text) { return parse_mode(false, text); }

#define EXPECT_PARSE_FATAL(call, message_re)                                                       \
    do {                                                                                           \
        ::testing::FLAGS_gtest_death_test_style = "threadsafe";                                    \
        EXPECT_EXIT(call, ::testing::ExitedWithCode(1), message_re);                               \
    } while(0)

// An unbased unsized literal is one bit value right after the apostrophe
// (IEEE 1800-2017 A.8.7): `'01` is `'0` followed by a stray number.
TEST(VerilogParserRejection, sv_unbased_unsized_two_digits)
{
    const std::string src = "module m(output logic [7:0] a);\n"
                            "  assign a = '01;\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "syntax error");
}

// §11.4.1 evaluates a left-hand index expression once; the ADR-0013
// desugaring clones the lvalue, so an index containing a subroutine or
// system call would be evaluated twice — rejected rather than mis-lowered.
TEST(VerilogParserRejection, sv_op_assign_lvalue_function_call)
{
    const std::string src = "module m;\n"
                            "  integer mem [0:3];\n"
                            "  function integer nid(input integer x);\n"
                            "    nid = x + 1;\n"
                            "  endfunction\n"
                            "  always @* mem[nid(0)] += 1;\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "evaluated twice");
}

TEST(VerilogParserRejection, sv_incdec_lvalue_function_call)
{
    const std::string src = "module m;\n"
                            "  integer mem [0:3];\n"
                            "  function integer nid(input integer x);\n"
                            "    nid = x + 1;\n"
                            "  endfunction\n"
                            "  always @* mem[nid(0)]++;\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "evaluated twice");
}

TEST(VerilogParserRejection, sv_op_assign_lvalue_system_call)
{
    const std::string src = "module m;\n"
                            "  integer mem [0:3];\n"
                            "  integer i;\n"
                            "  always @* mem[$signed(i)] += 1;\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "evaluated twice");
}

// A plain assignment with the same lvalue stays accepted — only the
// desugared forms clone the lvalue.
TEST(VerilogParserRejection, sv_plain_assign_lvalue_call_accepted)
{
    const std::string src = "module m;\n"
                            "  integer mem [0:3];\n"
                            "  function integer nid(input integer x);\n"
                            "    nid = x + 1;\n"
                            "  endfunction\n"
                            "  always @* mem[nid(0)] = mem[nid(0)] + 1;\n"
                            "endmodule\n";
    EXPECT_EQ(0, parse_sv(src));
}

// ADR-0013 §2 maximal munch: in SV mode `a--b` lexes as `a -- b` and is a
// syntax error (write `a - -b`), like every SV tool; Verilog mode keeps the
// 1364 tokenization.
TEST(VerilogParserRejection, sv_adjacent_decr_in_expression)
{
    const std::string src = "module m(input [3:0] a, b, output [3:0] y);\n"
                            "  assign y = a--b;\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "syntax error");
}

TEST(VerilogParserRejection, verilog_adjacent_incr_decr_accepted)
{
    const std::string src = "module m(a, b, y, z);\n"
                            "  input [3:0] a, b;\n"
                            "  output [3:0] y, z;\n"
                            "  assign y = a++b;\n"
                            "  assign z = a--b;\n"
                            "endmodule\n";
    EXPECT_EQ(0, parse_verilog(src));
}

// A tf declaration list shares one direction and one type across its names
// (IEEE 1800-2017 §13.3 / 1364-2005 §10.2): a subsequent name carrying its
// own data type is illegal and rejected.
TEST(VerilogParserRejection, tf_list_typed_directionless_name)
{
    const std::string src = "module m;\n"
                            "  task t;\n"
                            "    input reg [31:0] v, reg [15:0] a;\n"
                            "    begin\n"
                            "    end\n"
                            "  endtask\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "direction");
    EXPECT_PARSE_FATAL(parse_verilog(src), "direction");
}

// The var port kind (§23.2.2.3): a leading directionless 'var' port takes
// the default inout direction, and "an inout port shall not be [of a
// variable type]" (A.1.3 note 1) — the standard's own mh4 error case.
TEST(VerilogParserRejection, sv_var_port_leading_directionless)
{
    const std::string src = "module m(var x);\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "inout");
}

TEST(VerilogParserRejection, sv_var_port_inout)
{
    const std::string src = "module m(inout var logic x);\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "variable type");
}

// A tf default argument value belongs to the parenthesized (ANSI) list
// alone: "The use of defaults shall only be allowed with the ANSI style
// declarations" (IEEE 1800-2017 §13.5.3), and the body
// tf_port_declaration BNF has no default slot (A.2.7).
TEST(VerilogParserRejection, tf_body_default_value)
{
    const std::string src = "module m;\n"
                            "  task t;\n"
                            "    input logic [7:0] n = 8'd2;\n"
                            "    begin\n"
                            "    end\n"
                            "  endtask\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "parenthesized");
}

// Module port default values (§23.2.2.4) are not admitted — the tf
// default grammar must not leak into module ANSI ports.
TEST(VerilogParserRejection, sv_module_port_default_value)
{
    const std::string src = "module m(input logic x = 1'b0);\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "syntax error");
}

// 'var' names a variable kind; a net type on the same port contradicts it.
TEST(VerilogParserRejection, sv_var_port_net_kind)
{
    const std::string src = "module m(input var wire x);\n"
                            "endmodule\n";
    EXPECT_PARSE_FATAL(parse_sv(src), "net type");
}

// The legal shared-list form stays accepted, the bare names inheriting the
// declaration's type (§13.3 — the width fix pinned by the parser goldens).
TEST(VerilogParserRejection, tf_list_shared_type_accepted)
{
    const std::string src = "module m;\n"
                            "  task t;\n"
                            "    input [31:0] v, a;\n"
                            "    begin\n"
                            "    end\n"
                            "  endtask\n"
                            "endmodule\n";
    EXPECT_EQ(0, parse_sv(src));
    EXPECT_EQ(0, parse_verilog(src));
}

} // namespace

// The name after an end keyword (IEEE 1800-2017 §9.3.4 for a block; A.1.2,
// A.1.4, A.2.6, A.2.7 for a module, a generate block, a function and a
// task) repeats the name of what it closes.
TEST(VerilogParserRejection, sv_end_label_accepted)
{
    const std::string src = "package pk;\n"
                            "endpackage : pk\n"
                            "interface bus;\n"
                            "endinterface : bus\n"
                            "module t(input clk, input a, output reg y, output z);\n"
                            "  task automatic send(input d);\n"
                            "    y <= d;\n"
                            "  endtask : send\n"
                            "  function automatic f(input x);\n"
                            "    return x;\n"
                            "  endfunction : f\n"
                            "  if (1) begin : g\n"
                            "    assign z = f(a);\n"
                            "  end : g\n"
                            "  always @(posedge clk) begin : p\n"
                            "    fork : both\n"
                            "      send(a);\n"
                            "    join : both\n"
                            "  end : p\n"
                            "endmodule : t\n";
    EXPECT_EQ(parse_sv(src), 0);
    EXPECT_EQ(parse_sv("module or;\nendmodule : or\n"), 0);
}

TEST(VerilogParserRejection, sv_end_label_other_name)
{
    EXPECT_PARSE_FATAL(parse_sv("module t;\n  task a;\n  endtask : b\nendmodule\n"),
                       "the end label 'b' does not match 'a'");
    EXPECT_PARSE_FATAL(parse_sv("module t;\n  function void a();\n  endfunction : b\n"
                                "endmodule\n"),
                       "the end label 'b' does not match 'a'");
    EXPECT_PARSE_FATAL(parse_sv("module t;\n  initial begin : a\n  end : b\nendmodule\n"),
                       "the end label 'b' does not match 'a'");
    EXPECT_PARSE_FATAL(parse_sv("module t;\n  if (1) begin : a\n  end : b\nendmodule\n"),
                       "the end label 'b' does not match 'a'");
    EXPECT_PARSE_FATAL(parse_sv("module t;\n  initial fork : a\n  join : b\nendmodule\n"),
                       "the end label 'b' does not match 'a'");
    EXPECT_PARSE_FATAL(parse_sv("module t;\nendmodule : u\n"),
                       "the end label 'u' does not match 't'");
    EXPECT_PARSE_FATAL(parse_sv("package p;\nendpackage : q\n"),
                       "the end label 'q' does not match 'p'");
    EXPECT_PARSE_FATAL(parse_sv("interface i;\nendinterface : j\n"),
                       "the end label 'j' does not match 'i'");
}

TEST(VerilogParserRejection, sv_end_label_without_name)
{
    EXPECT_PARSE_FATAL(parse_sv("module t;\n  initial begin\n  end : b\nendmodule\n"),
                       "the end label 'b' closes a block that has no name");
}

// IEEE 1800-2017 A.6.8: `do statement_or_null while ( expression ) ;`, in a
// process as in a subroutine body, the null statement included. `do` is not
// an IEEE 1364-2005 keyword: a Verilog source may name a signal so.
TEST(VerilogParserRejection, sv_do_while_accepted)
{
    EXPECT_EQ(parse_sv("module t(input clk, input a, output reg y);\n"
                       "  function automatic int f(input int n);\n"
                       "    int k = 0;\n"
                       "    do k++; while (k < n);\n"
                       "    return k;\n"
                       "  endfunction\n"
                       "  task automatic w;\n"
                       "    do @(posedge clk); while (!a);\n"
                       "  endtask\n"
                       "  always @(posedge clk) begin\n"
                       "    do begin y = !y; if (a) continue; end while (y);\n"
                       "    do ; while (0);\n"
                       "  end\n"
                       "endmodule\n"),
              0);
    EXPECT_EQ(parse_verilog("module t(input do, output y);\n"
                            "  assign y = do;\n"
                            "endmodule\n"),
              0);
}

TEST(VerilogParserRejection, verilog_end_label)
{
    EXPECT_PARSE_FATAL(parse_verilog("module t;\n  task a;\n  endtask : a\nendmodule\n"),
                       "an end label requires SystemVerilog");
}

// Known gaps: constructs the parser handles wrongly today. Each test states
// the expected result and is disabled until the construct is supported;
// ctest lists it as not run, so the gap stays visible. A syntax error exits
// the process, so each parse runs in a child whose exit code is asserted:
// 0 for an accepted input, 1 for a rejected one.
#define EXPECT_PARSE_EXIT(call, code)                                                              \
    do {                                                                                           \
        ::testing::FLAGS_gtest_death_test_style = "threadsafe";                                    \
        EXPECT_EXIT(std::exit((call) == 0 ? 0 : 1), ::testing::ExitedWithCode(code), "");          \
    } while(0)

// IEEE 1800-2017 A.1.4 generate_block and §9.3.5: a label before `begin`
// names the block, like `begin : name`. Today: a syntax error at the colon.
TEST(KnownGap_Parser, DISABLED_label_before_begin)
{
    EXPECT_PARSE_EXIT(parse_sv("module t(input a, output y);\n"
                               "  if (1) g : begin\n"
                               "    assign y = a;\n"
                               "  end\n"
                               "endmodule\n"),
                      0);
}

// A.1.11 package_item has no generate construct (§27.3: generate regions
// "may only occur directly within a module"). Today a package accepts both
// forms.
TEST(KnownGap_Parser, DISABLED_generate_in_package)
{
    EXPECT_PARSE_EXIT(parse_sv("package p;\n"
                               "  if (1) begin : g\n"
                               "    localparam int K = 1;\n"
                               "  end\n"
                               "endpackage\n"),
                      1);
    EXPECT_PARSE_EXIT(parse_sv("package p;\n"
                               "  generate\n"
                               "    localparam int K = 1;\n"
                               "  endgenerate\n"
                               "endpackage\n"),
                      1);
}
