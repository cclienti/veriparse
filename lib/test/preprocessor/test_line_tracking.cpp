// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti

// Provenance tracking: filenames in `__FILE__ and in `line markers,
// line numbers in `__LINE__ and `line markers, across plain input
// and `include boundaries. These invariants are what makes downstream
// error messages point at the right place.

#include <gtest/gtest.h>
#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/preprocessor.hpp>
#include <veriparse/parser/verilog.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace
{

class LineTrackingFixture : public ::testing::Test
{
protected:
    void TearDown() override
    {
        std::error_code ec;
        fs::remove_all(m_dir, ec);
    }

    void mkdir_unique()
    {
        const ::testing::TestInfo *info = ::testing::UnitTest::GetInstance()->current_test_info();
        const std::string suffix =
            std::string(info ? info->name() : "anon") + "_" + std::to_string(::getpid());
        m_dir = fs::temp_directory_path() / ("veriparse_pp_lt_" + suffix);
        fs::create_directories(m_dir);
    }

    void write_file(const std::string &name, const std::string &content)
    {
        std::ofstream f(m_dir / name);
        f << content;
    }

    std::string preprocess_file(const std::string &name, bool sv_mode = true)
    {
        Veriparse::Parser::Preprocessor pp;
        pp.set_sv_mode(sv_mode);
        pp.add_include_dir(m_dir.string());
        std::ostringstream out;
        EXPECT_EQ(pp.preprocess((m_dir / name).string(), out), 0);
        return out.str();
    }

    fs::path m_dir;
};

// ---------- `__LINE__ accuracy in a single file -------------------

TEST(PreprocessorLineTracking, LineMacroAtKnownPosition)
{
    Veriparse::Parser::Preprocessor pp;
    pp.set_sv_mode(true);
    std::istringstream in("\n"                 // line 1
                          "\n"                 // line 2
                          "\n"                 // line 3
                          "// pad\n"           // line 4
                          "x = `__LINE__;\n"); // line 5
    std::ostringstream out;
    EXPECT_EQ(pp.preprocess(in, "<inline>", out), 0);
    EXPECT_NE(out.str().find("x = 5;"), std::string::npos);
}

TEST(PreprocessorLineTracking, LineMacroAfterMacroExpansion)
{
    // A multi-line macro body must not shift the source line counter:
    // __LINE__ on the line *after* the macro invocation reports the
    // original line in the source, not somewhere inside the body.
    Veriparse::Parser::Preprocessor pp;
    pp.set_sv_mode(true);
    std::istringstream in("`define PAD a + \\\n"
                          "             b + \\\n"
                          "             c\n"
                          "v = `PAD;\n"
                          "w = `__LINE__;\n");
    std::ostringstream out;
    EXPECT_EQ(pp.preprocess(in, "<inline>", out), 0);
    EXPECT_NE(out.str().find("w = 5;"), std::string::npos);
}

// ---------- `__FILE__ / `__LINE__ inside an included file ---------

TEST_F(LineTrackingFixture, LineMacroInsideIncludeRefersToIncludedFile)
{
    mkdir_unique();
    // hdr.vh has `__LINE__ on its own line 3. Once expanded it must
    // report 3 (the position in hdr.vh), not the include-site line.
    write_file("hdr.vh", "// padding 1\n"
                         "// padding 2\n"
                         "hi = `__LINE__;\n");
    write_file("top.v", "// top line 1\n"
                        "// top line 2\n"
                        "// top line 3\n"
                        "`include \"hdr.vh\"\n");
    const std::string out = preprocess_file("top.v");
    EXPECT_NE(out.find("hi = 3;"), std::string::npos);
}

TEST_F(LineTrackingFixture, FileMacroInsideIncludeRefersToIncludedFile)
{
    mkdir_unique();
    write_file("hdr.vh", "src = `__FILE__;\n");
    write_file("top.v", "`include \"hdr.vh\"\n");
    const std::string out = preprocess_file("top.v");
    // The substituted filename must be the header, not the top file.
    EXPECT_NE(out.find("hdr.vh"), std::string::npos);
    EXPECT_EQ(out.find("src = \"" + (m_dir / "top.v").string() + "\""), std::string::npos);
}

// ---------- `line marker positions on include enter / exit -------

TEST_F(LineTrackingFixture, IncludeEntryMarkerStartsAtLineOneOfHeader)
{
    mkdir_unique();
    write_file("hdr.vh", "wire from_hdr;\n");
    write_file("top.v", "// 1\n"
                        "// 2\n"
                        "`include \"hdr.vh\"\n");
    const std::string out = preprocess_file("top.v");
    // §22.12: entering an include emits "`line 1 "<incl>" 1".
    EXPECT_NE(out.find("`line 1 \"" + (m_dir / "hdr.vh").string() + "\" 1"), std::string::npos);
}

TEST_F(LineTrackingFixture, IncludeExitMarkerReturnsToLineAfterDirective)
{
    mkdir_unique();
    write_file("hdr.vh", "wire from_hdr;\n");
    // `include is on line 3 of top.v, so the exit marker must point
    // at line 4 of top.v (the next line after the directive).
    write_file("top.v", "// 1\n"
                        "// 2\n"
                        "`include \"hdr.vh\"\n"
                        "wire after_include;\n");
    const std::string out = preprocess_file("top.v");
    EXPECT_NE(out.find("`line 4 \"" + (m_dir / "top.v").string() + "\" 2"), std::string::npos);
}

// ---------- output line positions --------------------------------
//
// The output keeps one line per source line, so the parser reads each
// token at its source line: a line a directive consumes still ends in
// the output, and a macro expansion stays on the line of its use.

// Source line of the first output line holding `token`, following the
// `line markers. 0 when absent.
int source_line_of(const std::string &out, const std::string &token)
{
    std::istringstream lines(out);
    std::string line;
    int next = 1;
    while(std::getline(lines, line)) {
        if(line.rfind("`line ", 0) == 0) {
            next = std::stoi(line.substr(6));
            continue;
        }
        if(line.find(token) != std::string::npos) {
            return next;
        }
        ++next;
    }
    return 0;
}

std::string preprocess_text(const std::string &text, int expected_rc = 0)
{
    Veriparse::Parser::Preprocessor pp;
    pp.set_sv_mode(true);
    std::istringstream in(text);
    std::ostringstream out;
    EXPECT_EQ(pp.preprocess(in, "<inline>", out) != 0, expected_rc != 0);
    return out.str();
}

TEST(PreprocessorLineTracking, DirectiveLinesKeptInOutput)
{
    const std::string out = preprocess_text("`define A 1\n"         // 1
                                            "t2;\n"                 // 2
                                            "`define F(x) x // c\n" // 3
                                            "`undef A\n"            // 4
                                            "t5;\n"                 // 5
                                            "`define M a \\\n"      // 6
                                            "          b\n"         // 7
                                            "t8;\n");               // 8
    EXPECT_EQ(source_line_of(out, "t2;"), 2) << out;
    EXPECT_EQ(source_line_of(out, "t5;"), 5) << out;
    EXPECT_EQ(source_line_of(out, "t8;"), 8) << out;
}

TEST(PreprocessorLineTracking, SkippedLinesKeptInOutput)
{
    const std::string out = preprocess_text("`ifdef NOT_DEFINED\n" // 1
                                            "skipped;\n"           // 2
                                            "`define B 1\n"        // 3
                                            "`else\n"              // 4
                                            "t5;\n"                // 5
                                            "`endif\n"             // 6
                                            "`ifndef t5\n"         // 7
                                            "t8;\n"                // 8
                                            "`else\n"              // 9
                                            "skipped;\n"           // 10
                                            "`endif\n"             // 11
                                            "t12;\n");             // 12
    EXPECT_EQ(source_line_of(out, "t5;"), 5) << out;
    EXPECT_EQ(source_line_of(out, "t8;"), 8) << out;
    EXPECT_EQ(source_line_of(out, "t12;"), 12) << out;
    EXPECT_EQ(out.find("skipped"), std::string::npos) << out;
}

// A multi-line macro body keeps its newlines (§22.5.1), and a call can
// spread its actuals over lines: a `line marker at the next source line
// puts the output back on the source line numbers.
TEST(PreprocessorLineTracking, ExpansionLinesResynchronized)
{
    const std::string out = preprocess_text("`define PAD a + \\\n"  // 1
                                            "  b\n"                 // 2
                                            "`define F(x, y) x+y\n" // 3
                                            "v = `PAD;\n"           // 4
                                            "w = `F(1,\n"           // 5
                                            "       2);\n"          // 6
                                            "t7;\n");               // 7
    EXPECT_EQ(source_line_of(out, "v = a +"), 4) << out;
    EXPECT_NE(out.find("v = a + \n  b;"), std::string::npos) << out;
    EXPECT_EQ(source_line_of(out, "w = 1+2;"), 5) << out;
    EXPECT_EQ(source_line_of(out, "t7;"), 7) << out;
}

TEST(PreprocessorLineTracking, MissingIncludeLineKept)
{
    const std::string out = preprocess_text("`include \"no_such_file.vh\"\n" // 1
                                            "t2;\n",                         // 2
                                            1);
    EXPECT_EQ(source_line_of(out, "t2;"), 2) << out;
}

// ---------- diagnostics inside a macro expansion ------------------

// A diagnostic raised while scanning an expansion names the line of the
// macro use, and `__LINE__ in a macro body is the line of its use.
TEST(PreprocessorLineTracking, ExpansionDiagnosticsAtUseLine)
{
    auto log = std::make_shared<std::ostringstream>();
    Veriparse::Logger::remove_all_sinks();
    Veriparse::Logger::add_stream_sink(log);
    const std::string out = preprocess_text("module m;\n"                     // 1
                                            "\n"                              // 2
                                            "`define BAD(x) x `undef_thing\n" // 3
                                            "`define HERE `__LINE__\n"        // 4
                                            "wire w = `BAD(a);\n"             // 5
                                            "wire h = `HERE;\n");             // 6
    Veriparse::Logger::flush();
    Veriparse::Logger::remove_all_sinks();
    EXPECT_NE(log->str().find("line 5: unknown compiler directive '`undef_thing'"),
              std::string::npos)
        << log->str();
    EXPECT_NE(out.find("wire h = 6;"), std::string::npos) << out;
}

// The parser reads the preprocessed text: a lexer error after `define
// lines, a multi-line expansion and a multi-line call is reported at its
// source line.
TEST(PreprocessorLineTracking, ParserErrorAtSourceLine)
{
    const std::string out = preprocess_text("module m(output y, output z);\n" // 1
                                            "`define ONE 1'b1\n"              // 2
                                            "`define OR(a, b) a | \\\n"       // 3
                                            "                 b\n"            // 4
                                            "  assign z = `OR(1'b0,\n"        // 5
                                            "                 1'b1);\n"       // 6
                                            "\n"                              // 7
                                            "  assign y = `ONE \x01;\n"       // 8
                                            "endmodule\n");                   // 9
    auto log = std::make_shared<std::ostringstream>();
    Veriparse::Logger::remove_all_sinks();
    Veriparse::Logger::add_stream_sink(log);
    Veriparse::Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream in(out);
    EXPECT_NE(verilog.parse(in), 0);
    Veriparse::Logger::flush();
    Veriparse::Logger::remove_all_sinks();
    EXPECT_NE(log->str().find("line 8, unexpected character 0x01"), std::string::npos)
        << log->str() << out;
}

} // namespace
