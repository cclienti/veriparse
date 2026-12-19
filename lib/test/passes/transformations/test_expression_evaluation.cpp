// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "../../helpers/helpers.hpp"

#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/resolve_module.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/AST/nodes.hpp>

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace Veriparse;

static TestHelpers test_helpers("lib/test/passes/transformations/testcases/");

TEST(PassesTransformation_ExpressionEvaluation, expression_evaluation0)
{
    ENABLE_LOGGER;

    Parser::Verilog verilog;
    verilog.parse(test_helpers.get_verilog_filename(test_name));
    AST::Node::Ptr source = verilog.get_source();
    ASSERT_TRUE(source != nullptr);
    test_helpers.render_node_to_dot_file(source, test_string + ".dot");

    AST::Node::ListPtr node_defs =
        AST::cast_to<AST::Source>(source)->get_description()->get_definitions();
    AST::Node::ListPtr module_stmt = AST::cast_to<AST::Module>(node_defs->front())->get_items();

    // TEST1 localparam
    AST::Node::Ptr rvalue1 = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr expr1 = AST::cast_to<AST::Rvalue>(rvalue1)->get_var();
    AST::Node::Ptr eval1 = Passes::Transformations::ExpressionEvaluation().evaluate_node(expr1);
    ASSERT_TRUE(eval1 != nullptr);
    ASSERT_EQ(7, AST::cast_to<AST::IntConstN>(eval1)->get_value());

    // X localparam
    module_stmt->pop_front();
    AST::Node::Ptr rvalue2 = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr expr2 = AST::cast_to<AST::Rvalue>(rvalue2)->get_var();
    Passes::Transformations::ExpressionEvaluation::ReplaceMap map_id;
    map_id["X"] = AST::cast_to<AST::Constant>(expr2);

    // Y localparam
    module_stmt->pop_front();
    AST::Node::Ptr rvalue3 = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr expr3 = AST::cast_to<AST::Rvalue>(rvalue3)->get_var();
    AST::Node::Ptr eval3 =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(expr3);
    ASSERT_TRUE(eval3 != nullptr);
    ASSERT_EQ(5.0, AST::cast_to<AST::FloatConst>(eval3)->get_value());

    // Z localparam
    map_id["i"] = std::make_shared<AST::IntConstN>(10, -1, true, 1);
    module_stmt->pop_front();
    AST::Node::Ptr rvalue4 = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr expr4 = AST::cast_to<AST::Rvalue>(rvalue4)->get_var();
    AST::Node::Ptr eval4 =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(expr4);
    ASSERT_TRUE(eval4 != nullptr);
    ASSERT_EQ(-228, AST::cast_to<AST::IntConstN>(eval4)->get_value());

    map_id["i"] = std::make_shared<AST::IntConstN>(10, -1, true, 0);
    AST::Node::Ptr eval4_2 =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(expr4);
    ASSERT_TRUE(eval4_2 != nullptr);
    ASSERT_EQ(-218, AST::cast_to<AST::IntConstN>(eval4_2)->get_value());

    // A localparam
    module_stmt->pop_front();
    AST::Node::Ptr rvalueA = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprA = AST::cast_to<AST::Rvalue>(rvalueA)->get_var();
    AST::Node::Ptr evalA =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprA);
    ASSERT_TRUE(evalA != nullptr);
    ASSERT_EQ(6, AST::cast_to<AST::IntConstN>(evalA)->get_value());

    // B localparam
    module_stmt->pop_front();
    AST::Node::Ptr rvalueB = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprB = AST::cast_to<AST::Rvalue>(rvalueB)->get_var();
    AST::Node::Ptr evalB =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprB);
    ASSERT_TRUE(evalB != nullptr);
    ASSERT_EQ(0xFFFFFFFF, AST::cast_to<AST::IntConstN>(evalB)->get_value());

    // C localparam
    module_stmt->pop_front();
    AST::Node::Ptr rvalueC = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprC = AST::cast_to<AST::Rvalue>(rvalueC)->get_var();
    AST::Node::Ptr evalC =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprC);
    ASSERT_TRUE(evalC != nullptr);
    ASSERT_EQ(14, AST::cast_to<AST::IntConstN>(evalC)->get_value());

    // D localparam
    module_stmt->pop_front();
    AST::Node::Ptr rvalueD = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprD = AST::cast_to<AST::Rvalue>(rvalueD)->get_var();
    AST::Node::Ptr evalD =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprD);
    ASSERT_TRUE(evalD != nullptr);
    ASSERT_EQ(-2, AST::cast_to<AST::IntConstN>(evalD)->get_value());

    // E localparam
    module_stmt->pop_front();
    AST::Node::Ptr rvalueE = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprE = AST::cast_to<AST::Rvalue>(rvalueE)->get_var();
    AST::Node::Ptr evalE =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprE);
    ASSERT_TRUE(evalE != nullptr);
    ASSERT_EQ(2, AST::cast_to<AST::IntConstN>(evalE)->get_value());

    // F localparam
    module_stmt->pop_front();
    map_id["MYVAR"] = std::make_shared<AST::IntConstN>(10, -1, true, 5);
    AST::Node::Ptr rvalueF = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprF = AST::cast_to<AST::Rvalue>(rvalueF)->get_var();
    AST::Node::Ptr evalF =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprF);
    ASSERT_TRUE(evalF != nullptr);
    ASSERT_EQ(1, AST::cast_to<AST::IntConstN>(evalF)->get_value());

    // G localparam
    module_stmt->pop_front();
    map_id["MYVAR"] = std::make_shared<AST::IntConstN>(10, 4, true, 5);
    AST::Node::Ptr rvalueG = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprG = AST::cast_to<AST::Rvalue>(rvalueG)->get_var();
    AST::Node::Ptr evalG =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprG);
    ASSERT_TRUE(evalG != nullptr);
    ASSERT_EQ(0, AST::cast_to<AST::IntConstN>(evalG)->get_value());

    // H localparam
    module_stmt->pop_front();
    map_id["MYVAR"] = std::make_shared<AST::IntConstN>(10, 4, true, 47);
    AST::Node::Ptr rvalueH = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprH = AST::cast_to<AST::Rvalue>(rvalueH)->get_var();
    AST::Node::Ptr evalH =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprH);
    ASSERT_TRUE(evalH != nullptr);
    ASSERT_EQ(5, AST::cast_to<AST::IntConstN>(evalH)->get_value());

    // I localparam
    module_stmt->pop_front();
    map_id["MYVAR"] = std::make_shared<AST::IntConstN>(10, 32, false, 0x12345678);
    AST::Node::Ptr rvalueI = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprI = AST::cast_to<AST::Rvalue>(rvalueI)->get_var();
    AST::Node::Ptr evalI =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprI);
    ASSERT_TRUE(evalI != nullptr);
    ASSERT_EQ(0x34, AST::cast_to<AST::IntConstN>(evalI)->get_value());

    // J localparam
    module_stmt->pop_front();
    map_id["MYVAR"] = std::make_shared<AST::IntConstN>(10, 32, false, 0x12345678);
    AST::Node::Ptr rvalueJ = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprJ = AST::cast_to<AST::Rvalue>(rvalueJ)->get_var();
    AST::Node::Ptr evalJ =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprJ);
    ASSERT_TRUE(evalJ != nullptr);
    ASSERT_EQ(0x12, AST::cast_to<AST::IntConstN>(evalJ)->get_value());

    // K localparam
    module_stmt->pop_front();
    AST::Node::Ptr rvalueK = AST::cast_to<AST::Param>(module_stmt->front())->get_value();
    AST::Node::Ptr exprK = AST::cast_to<AST::Rvalue>(rvalueK)->get_var();
    AST::Node::Ptr evalK =
        Passes::Transformations::ExpressionEvaluation(map_id).evaluate_node(exprK);
    ASSERT_TRUE(evalK != nullptr);
    // ~32'h0 is an unsigned 32-bit vector: all ones, not -1.
    ASSERT_EQ(mpz_class(0xFFFFFFFFULL), AST::cast_to<AST::IntConstN>(evalK)->get_value());
}

namespace
{

// The expression written as the value of the only parameter of a module.
AST::Node::Ptr expression(const std::string &text)
{
    Parser::Verilog verilog;
    verilog.set_sv_mode(true);
    std::istringstream iss("module t;\n  localparam P = " + text + ";\nendmodule\n");
    if(verilog.parse(iss) || !verilog.get_source()) {
        return nullptr;
    }
    const AST::Node::ListPtr definitions =
        AST::cast_to<AST::Source>(verilog.get_source())->get_description()->get_definitions();
    const AST::Node::ListPtr items = AST::cast_to<AST::Module>(definitions->front())->get_items();
    return AST::cast_to<AST::Rvalue>(AST::cast_to<AST::Param>(items->front())->get_value())
        ->get_var();
}

} // namespace

// Each reader of a constant asks for what it needs, and a real is converted
// for it (IEEE 1800-2017 §6.12.2, §11.4.7, §12.4).
TEST(PassesTransformation_ExpressionEvaluation, truth_of_a_value)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    const std::vector<std::pair<std::string, bool>> rows = {
        {"0.4", true}, {"0.0", false}, {"1.5 - 1.5", false}, {"3'd4", true}, {"2'b00", false},
    };
    for(const auto &row : rows) {
        bool value = !row.second;
        ASSERT_TRUE(evaluation.evaluate_truth(expression(row.first), value)) << row.first;
        EXPECT_EQ(value, row.second) << row.first;
    }
}

TEST(PassesTransformation_ExpressionEvaluation, count_and_integer_round_a_real)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    const std::vector<std::pair<std::string, int>> rows = {
        {"2.5", 3}, {"2.4", 2}, {"-2.5", -3}, {"-2.6", -3}, {"7", 7}, {"0.5 * 5", 3},
    };
    for(const auto &row : rows) {
        mpz_class count, integer;
        ASSERT_TRUE(evaluation.evaluate_count(expression(row.first), count)) << row.first;
        ASSERT_TRUE(evaluation.evaluate_integer(expression(row.first), integer)) << row.first;
        EXPECT_EQ(count, row.second) << row.first;
        EXPECT_EQ(integer, row.second) << row.first;
    }
}

TEST(PassesTransformation_ExpressionEvaluation, real_of_a_value)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    double value = 0.0;
    ASSERT_TRUE(evaluation.evaluate_real(expression("2.5 * 2"), value));
    EXPECT_EQ(value, 5.0);
    ASSERT_TRUE(evaluation.evaluate_real(expression("4'd9"), value));
    EXPECT_EQ(value, 9.0);
}

// A whole real is accepted as a position; another one is refused (IEEE
// 1800-2017 §6.12.1).
TEST(PassesTransformation_ExpressionEvaluation, position_of_a_real)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    mpz_class value;
    ASSERT_TRUE(evaluation.evaluate_position(expression("2.0 * 2"), value));
    EXPECT_EQ(value, 4);
    ASSERT_TRUE(evaluation.evaluate_position(expression("8'd12"), value));
    EXPECT_EQ(value, 12);
    EXPECT_THROW(evaluation.evaluate_position(expression("2.5"), value),
                 Passes::Transformations::IllegalExpression);
}

// The run stops at a range, an index or a replication count given a real
// that is not whole: no output is written.
TEST(PassesTransformation_ExpressionEvaluation, real_position_stops_the_run)
{
    const std::vector<std::string> items = {
        "localparam real W = 2.5; logic [W:0] y;",
        "localparam logic [7:0] C = 8'd9; logic o; assign o = C[1.5];",
        "logic [1:0] y; logic [7:0] o; assign o = {2.5{y}};",
    };
    for(const std::string &item : items) {
        Parser::Verilog verilog;
        verilog.set_sv_mode(true);
        std::istringstream iss("module t;\n  " + item + "\nendmodule\n");
        ASSERT_EQ(verilog.parse(iss), 0) << item;
        Passes::Analysis::Module::ModulesMap modules_map;
        Passes::Analysis::Module::get_module_dictionary(verilog.get_source(), modules_map);
        Passes::Transformations::ResolveModule resolve(AST::ParamArg::ListPtr(), modules_map, true);
        EXPECT_THROW(resolve.run(modules_map["t"]), Passes::Transformations::IllegalExpression)
            << item;
    }
}

// An operator with a real operand is real when it takes reals; an integral
// operand of it is evaluated at its own type, then converted (IEEE 1800-2017
// §11.3.1, §11.8.2).
TEST(PassesTransformation_ExpressionEvaluation, real_operators)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    const std::vector<std::pair<std::string, double>> rows = {
        {"3.0 / 2 * 100", 150.0},
        {"5.0 / 2", 2.5},
        {"2.0 ** 3 + 2.0 ** -1 * 4", 10.0},
        {"2 ** 0.5 * 2 ** 0.5", 2.0000000000000004},
        {"4'd15 + 4'd1 + 1.5", 1.5},
        {"1.5 + (8'sd253 + 0)", -1.5},
        {"(-7 / -3) + 0.5", 2.5},
        {"-(2'b11) + 0.5", 1.5},
        {"1.5 ? 2 : 2.5", 2.0},
        {"0.0 ? 2 : 2.5", 2.5},
        {"-(1.5)", -1.5},
    };
    for(const auto &row : rows) {
        const AST::Node::Ptr value = evaluation.evaluate_node(expression(row.first));
        ASSERT_TRUE(value && value->is_node_type(AST::NodeType::FloatConst)) << row.first;
        EXPECT_EQ(AST::cast_to<AST::FloatConst>(value)->get_value(), row.second) << row.first;
    }
}

// A comparison and a logical operator give one unsigned bit; the operands of
// a comparison with a real one are compared as reals.
TEST(PassesTransformation_ExpressionEvaluation, real_comparisons)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    const std::vector<std::pair<std::string, int>> rows = {
        {"1.5 > 1", 1},
        {"-(16'd1000 / 2) <= 6.0", 0},
        {"2.5 == 2.5", 1},
        {"0.4 && 1", 1},
        {"0.0 || 0", 0},
        {"!0.4", 0},
        {"(2'b11 + 4'd15) < 2.5", 1},
    };
    for(const auto &row : rows) {
        const AST::Node::Ptr value = evaluation.evaluate_node(expression(row.first));
        ASSERT_TRUE(value && value->is_node_type(AST::NodeType::IntConstN)) << row.first;
        const auto &number = AST::cast_to<AST::IntConstN>(value);
        EXPECT_EQ(number->get_size(), 1) << row.first;
        EXPECT_EQ(number->get_value(), row.second) << row.first;
    }
}

// A result that is infinite or not a number is no constant.
TEST(PassesTransformation_ExpressionEvaluation, real_without_value)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    for(const std::string text : {"1.0 / 0.0", "0.0 / 0.0", "(1.0 / 0.0) > 1", "10.0 ** 400"}) {
        EXPECT_EQ(evaluation.evaluate_node(expression(text)), nullptr) << text;
    }
}

// A size cast rounds a real, and the integer is signed (§6.12.2, §6.24.1).
TEST(PassesTransformation_ExpressionEvaluation, size_cast_of_a_real)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    const AST::Node::Ptr value = evaluation.evaluate_node(expression("16'(-0.5)"));
    ASSERT_TRUE(value && value->is_node_type(AST::NodeType::IntConstN));
    const auto &number = AST::cast_to<AST::IntConstN>(value);
    EXPECT_EQ(number->get_size(), 16);
    EXPECT_EQ(Generators::VerilogGenerator().render(value), "16'sd65535");
}

// An operator that does not take a real is an error that names it (Table
// 11-1).
TEST(PassesTransformation_ExpressionEvaluation, operator_refuses_a_real)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    for(const std::string text : {"4.0 % 2", "4.0 & 1", "4.0 | 1", "4.0 ^ 1", "~4.0", "4.0 << 1",
                                  "1 << 4.0", "&4.0", "4.0 === 4.0", "1.5 ? 4.0 % 2 : 1"}) {
        EXPECT_THROW(evaluation.evaluate_node(expression(text)),
                     Passes::Transformations::IllegalExpression)
            << text;
    }
}

// Assigned to a destination of unknown width, '1 has no value: it sets every
// bit of that width (IEEE 1800-2017 §5.7.1). '0 has the same value at any
// width.
TEST(PassesTransformation_ExpressionEvaluation, unbased_unsized_unknown_width)
{
    ENABLE_LOGGER;
    Passes::Transformations::ExpressionEvaluation evaluation;
    EXPECT_EQ(evaluation.evaluate_assigned(expression("'1 + 4'd0")), nullptr);
    EXPECT_EQ(evaluation.evaluate_assigned(expression("~'0")), nullptr);
    const AST::Node::Ptr zero = evaluation.evaluate_assigned(expression("'0 + 4'd2"));
    ASSERT_NE(zero, nullptr);
    EXPECT_EQ(Generators::VerilogGenerator().render(zero), "4'h2");
}
