// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/analysis/statement.hpp>
#include <veriparse/AST/node_cast.hpp>
#include <map>

namespace Veriparse
{
namespace Passes
{
namespace Analysis
{

std::string Statement::identifier_key(const AST::Identifier::Ptr &id)
{
    std::string key;
    const auto &hier = id->get_hier();
    if(hier && hier->get_labellist()) {
        for(const auto &label : *hier->get_labellist()) {
            key += label->get_name();
            if(label->get_loop()) {
                if(!label->get_loop()->is_node_type(AST::NodeType::IntConstN)) {
                    return ""; // indexed by a variable: no static identity
                }
                key +=
                    "[" + AST::cast_to<AST::IntConstN>(label->get_loop())->get_value().str() + "]";
            }
            key += ".";
        }
    }
    key += id->get_name();
    return key;
}

void Statement::collect_identifier_names(const AST::Node::Ptr &node, std::set<std::string> &names)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::Identifier)) {
        const std::string key = identifier_key(AST::cast_to<AST::Identifier>(node));
        if(!key.empty()) {
            names.insert(key);
        }
        return;
    }
    const auto &children = node->get_children();
    for(const auto &child : *children) {
        collect_identifier_names(child, names);
    }
}

std::string Statement::lvalue_target(const AST::Lvalue::Ptr &lvalue)
{
    if(!lvalue || !lvalue->get_var()) {
        return "";
    }
    if(!lvalue->get_var()->is_node_type(AST::NodeType::Identifier)) {
        return "";
    }
    return identifier_key(AST::cast_to<AST::Identifier>(lvalue->get_var()));
}

std::string Statement::nba_target(const AST::NonblockingSubstitution::Ptr &nba)
{
    return lvalue_target(nba->get_left());
}

void Statement::collect_call_names(const AST::Node::Ptr &node, std::set<std::string> &names)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::TaskCall) || node->is_node_type(AST::NodeType::Call)) {
        names.insert(AST::cast_to<AST::Call>(node)->get_name());
    }
    const auto &children = node->get_children();
    for(const auto &child : *children) {
        collect_call_names(child, names);
    }
}

void Statement::collect_lvalue_bases(const AST::Node::Ptr &node, std::set<std::string> &names)
{
    if(!node) {
        return;
    }
    switch(node->get_node_type()) {
    case AST::NodeType::Identifier: {
        // A hierarchical write (bus.ack, u.q) keys by its full path: it
        // never aliases this module's register of the same leaf name. One
        // with no static identity names no single storage, so it drives
        // nothing this set can speak for.
        const std::string key = identifier_key(AST::cast_to<AST::Identifier>(node));
        if(!key.empty()) {
            names.insert(key);
        }
        return;
    }
    case AST::NodeType::Lvalue:
        collect_lvalue_bases(AST::cast_to<AST::Lvalue>(node)->get_var(), names);
        return;
    case AST::NodeType::Pointer:
        collect_lvalue_bases(AST::cast_to<AST::Pointer>(node)->get_var(), names);
        return;
    case AST::NodeType::Partselect:
        collect_lvalue_bases(AST::cast_to<AST::Partselect>(node)->get_var(), names);
        return;
    case AST::NodeType::PartselectIndexed:
    case AST::NodeType::PartselectPlusIndexed:
    case AST::NodeType::PartselectMinusIndexed:
        // The base is driven; the index expression is a read.
        collect_lvalue_bases(AST::cast_to<AST::PartselectIndexed>(node)->get_var(), names);
        return;
    default: {
        // Concatenations and anything else: every child may name a target.
        const auto &children = node->get_children();
        for(const auto &child : *children) {
            collect_lvalue_bases(child, names);
        }
        return;
    }
    }
}

bool Statement::reads_arguments_later(const std::string &syscall)
{
    static const std::set<std::string> names = {
        "strobe",   "strobeb",   "strobeh",   "strobeo",   "fstrobe",  "fstrobeb",
        "fstrobeh", "fstrobeo",  "monitor",   "monitorb",  "monitorh", "monitoro",
        "fmonitor", "fmonitorb", "fmonitorh", "fmonitoro", "dumpvars", "dumpports"};
    return names.count(syscall) != 0;
}

void Statement::collect_system_writes(const AST::Node::Ptr &node, std::set<std::string> &names)
{
    if(!node) {
        return;
    }
    if(node->is_node_type(AST::NodeType::SystemCall)) {
        // The first argument written, and whether all those after it are.
        struct Written
        {
            std::size_t first;
            bool rest;
        };
        static const std::map<std::string, Written> writers = {
            {"readmemb", {1, false}},     {"readmemh", {1, false}},
            {"sreadmemb", {0, false}},    {"sreadmemh", {0, false}},
            {"sscanf", {2, true}},        {"fscanf", {2, true}},
            {"fgets", {0, false}},        {"fread", {0, false}},
            {"cast", {0, false}},         {"value$plusargs", {1, false}},
            {"sformat", {0, false}},      {"swrite", {0, false}},
            {"swriteb", {0, false}},      {"swriteh", {0, false}},
            {"swriteo", {0, false}},      {"ferror", {1, false}},
            {"random", {0, false}},       {"dist_uniform", {0, false}},
            {"dist_normal", {0, false}},  {"dist_exponential", {0, false}},
            {"dist_poisson", {0, false}}, {"dist_chi_square", {0, false}},
            {"dist_t", {0, false}},       {"dist_erlang", {0, false}}};
        static const std::set<std::string> readers = {"display",
                                                      "displayb",
                                                      "displayh",
                                                      "displayo",
                                                      "write",
                                                      "writeb",
                                                      "writeh",
                                                      "writeo",
                                                      "fdisplay",
                                                      "fdisplayb",
                                                      "fdisplayh",
                                                      "fdisplayo",
                                                      "fwrite",
                                                      "fwriteb",
                                                      "fwriteh",
                                                      "fwriteo",
                                                      "finish",
                                                      "stop",
                                                      "exit",
                                                      "fatal",
                                                      "error",
                                                      "warning",
                                                      "info",
                                                      "fopen",
                                                      "fclose",
                                                      "fflush",
                                                      "feof",
                                                      "fgetc",
                                                      "ungetc",
                                                      "fseek",
                                                      "ftell",
                                                      "rewind",
                                                      "writememb",
                                                      "writememh",
                                                      "swritememb",
                                                      "swritememh",
                                                      "time",
                                                      "stime",
                                                      "realtime",
                                                      "timeformat",
                                                      "printtimescale",
                                                      "urandom",
                                                      "urandom_range",
                                                      "test$plusargs",
                                                      "sformatf",
                                                      "psprintf",
                                                      "system",
                                                      "dumpfile",
                                                      "dumpon",
                                                      "dumpoff",
                                                      "dumpall",
                                                      "dumpflush",
                                                      "dumplimit",
                                                      "monitoron",
                                                      "monitoroff",
                                                      "asserton",
                                                      "assertoff",
                                                      "assertkill",
                                                      "assertcontrol",
                                                      "assertpasson",
                                                      "assertpassoff",
                                                      "assertfailon",
                                                      "assertfailoff",
                                                      "clog2",
                                                      "bits",
                                                      "size",
                                                      "left",
                                                      "right",
                                                      "high",
                                                      "low",
                                                      "increment",
                                                      "dimensions",
                                                      "unpacked_dimensions",
                                                      "typename",
                                                      "signed",
                                                      "unsigned",
                                                      "countones",
                                                      "countbits",
                                                      "onehot",
                                                      "onehot0",
                                                      "isunknown",
                                                      "isunbounded",
                                                      "rtoi",
                                                      "itor",
                                                      "realtobits",
                                                      "bitstoreal",
                                                      "shortrealtobits",
                                                      "bitstoshortreal",
                                                      "ln",
                                                      "log10",
                                                      "exp",
                                                      "sqrt",
                                                      "pow",
                                                      "floor",
                                                      "ceil",
                                                      "sin",
                                                      "cos",
                                                      "tan",
                                                      "asin",
                                                      "acos",
                                                      "atan",
                                                      "atan2",
                                                      "hypot",
                                                      "sinh",
                                                      "cosh",
                                                      "tanh",
                                                      "asinh",
                                                      "acosh",
                                                      "atanh"};
        const auto &call = AST::cast_to<AST::SystemCall>(node);
        const auto &args = call->get_args();
        const std::string &name = call->get_syscall();
        const auto &writer = writers.find(name);
        if(args && !readers.count(name) && !reads_arguments_later(name)) {
            const std::size_t first = writer != writers.end() ? writer->second.first : 0;
            const bool rest = writer == writers.end() || writer->second.rest;
            std::size_t position = 0;
            for(const auto &arg : *args) {
                if(position == first || (rest && position > first)) {
                    collect_lvalue_bases(arg, names);
                }
                ++position;
            }
        }
    }
    const auto &children = node->get_children();
    for(const auto &child : *children) {
        collect_system_writes(child, names);
    }
}

void Statement::collect_driven(const AST::Node::Ptr &node, std::set<std::string> &names)
{
    if(!node) {
        return;
    }
    switch(node->get_node_type()) {
    case AST::NodeType::NonblockingSubstitution:
    case AST::NodeType::BlockingSubstitution:
    case AST::NodeType::Assign:
        collect_lvalue_bases(AST::to_node(AST::cast_to<AST::Assign>(node)->get_left()), names);
        return;
    default: {
        const auto &children = node->get_children();
        for(const auto &child : *children) {
            collect_driven(child, names);
        }
        return;
    }
    }
}

void Statement::collect_declaration_names(const AST::Node::Ptr &node, std::set<std::string> &names)
{
    if(!node) {
        return;
    }
    const auto &decl = std::dynamic_pointer_cast<AST::Declaration>(node);
    if(decl) {
        names.insert(decl->get_name());
        return;
    }
    const auto &children = node->get_children();
    for(const auto &child : *children) {
        collect_declaration_names(child, names);
    }
}

void Statement::collect_reads(const AST::Node::Ptr &node, std::set<std::string> &reads)
{
    if(!node) {
        return;
    }
    switch(node->get_node_type()) {
    case AST::NodeType::Block: {
        const auto &stmts = AST::cast_to<AST::Block>(node)->get_statements();
        if(stmts) {
            for(const auto &stmt : *stmts) {
                collect_reads(stmt, reads);
            }
        }
        break;
    }
    case AST::NodeType::NonblockingSubstitution: {
        const auto &nba = AST::cast_to<AST::NonblockingSubstitution>(node);
        collect_identifier_names(AST::to_node(nba->get_right()), reads);
        // The index expressions of a select on the left are reads; the
        // signal selected from is not.
        AST::Node::Ptr target = nba->get_left() ? nba->get_left()->get_var() : nullptr;
        while(target) {
            switch(target->get_node_type()) {
            case AST::NodeType::Pointer: {
                const auto &sel = AST::cast_to<AST::Pointer>(target);
                collect_identifier_names(sel->get_ptr(), reads);
                target = sel->get_var();
                break;
            }
            case AST::NodeType::Partselect: {
                const auto &sel = AST::cast_to<AST::Partselect>(target);
                collect_identifier_names(sel->get_msb(), reads);
                collect_identifier_names(sel->get_lsb(), reads);
                target = sel->get_var();
                break;
            }
            case AST::NodeType::PartselectIndexed:
            case AST::NodeType::PartselectPlusIndexed:
            case AST::NodeType::PartselectMinusIndexed: {
                const auto &sel = AST::cast_to<AST::PartselectIndexed>(target);
                collect_identifier_names(sel->get_index(), reads);
                collect_identifier_names(sel->get_size(), reads);
                target = sel->get_var();
                break;
            }
            default:
                target = nullptr;
                break;
            }
        }
        break;
    }
    case AST::NodeType::IfStatement: {
        const auto &ifs = AST::cast_to<AST::IfStatement>(node);
        collect_identifier_names(ifs->get_cond(), reads);
        collect_reads(ifs->get_true_statement(), reads);
        collect_reads(ifs->get_false_statement(), reads);
        break;
    }
    case AST::NodeType::CaseStatement:
    case AST::NodeType::CasexStatement:
    case AST::NodeType::CasezStatement: {
        const auto &cs = AST::cast_to<AST::CaseStatement>(node);
        collect_identifier_names(cs->get_comp(), reads);
        const auto &caselist = cs->get_caselist();
        if(caselist) {
            for(const auto &arm : *caselist) {
                const auto &conds = arm->get_cond();
                if(conds) {
                    for(const auto &value : *conds) {
                        collect_identifier_names(value, reads);
                    }
                }
                collect_reads(arm->get_statement(), reads);
            }
        }
        break;
    }
    case AST::NodeType::SingleStatement:
        collect_reads(AST::cast_to<AST::SingleStatement>(node)->get_statement(), reads);
        break;
    case AST::NodeType::SystemCall:
        collect_identifier_names(node, reads);
        break;
    case AST::NodeType::ImmediateAssert:
    case AST::NodeType::ImmediateAssume:
    case AST::NodeType::ImmediateCover: {
        const auto &assertion = AST::cast_to<AST::ImmediateAssertion>(node);
        collect_identifier_names(assertion->get_cond(), reads);
        collect_reads(assertion->get_pass_statement(), reads);
        collect_reads(assertion->get_fail_statement(), reads);
        break;
    }
    case AST::NodeType::Pragmalist: {
        // An attributed statement reads what the statement reads.
        const auto &stmts = AST::cast_to<AST::Pragmalist>(node)->get_statements();
        if(stmts) {
            for(const auto &stmt : *stmts) {
                collect_reads(stmt, reads);
            }
        }
        break;
    }
    default:
        break;
    }
}

int Statement::first_reference(const AST::Node::Ptr &node, const std::string &name)
{
    if(!node) {
        return 0;
    }
    if(node->is_node_type(AST::NodeType::NonblockingSubstitution) ||
       node->is_node_type(AST::NodeType::BlockingSubstitution)) {
        const auto &parts = node->get_children();
        if(!parts || parts->empty()) {
            return 0;
        }
        const AST::Node::Ptr left = parts->front();
        std::set<std::string> targets;
        collect_driven(node, targets);
        if(targets.count(name)) {
            // Program order within one statement is RHS-then-commit, so
            // a self-read on the right counts as a read.
            std::set<std::string> rhs_reads;
            for(const auto &child : *parts) {
                if(child != left) {
                    collect_identifier_names(child, rhs_reads);
                }
            }
            return rhs_reads.count(name) ? -1 : 1;
        }
        std::set<std::string> reads;
        collect_identifier_names(node, reads);
        return reads.count(name) ? -1 : 0;
    }
    if(node->is_node_category(AST::NodeType::Identifier) &&
       identifier_key(AST::cast_to<AST::Identifier>(node)) == name) {
        // Outside an assignment — a condition, an event control, a bound,
        // an actual — an occurrence can only read.
        return -1;
    }
    const auto &children = node->get_children();
    if(children) {
        for(const auto &child : *children) {
            const int verdict = first_reference(child, name);
            if(verdict) {
                return verdict;
            }
        }
    }
    return 0;
}

} // namespace Analysis
} // namespace Passes
} // namespace Veriparse
