// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "config.hpp"
#include "tool_output.hpp"
#include "parameters_overloading.hpp"
#include "state_attribute.hpp"

#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/preprocessor.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/analysis/output_check.hpp>
#include <veriparse/passes/analysis/synthesizable_check.hpp>
#include <veriparse/passes/analysis/unique_declaration.hpp>
#include <veriparse/passes/transformations/module_flattener.hpp>
#include <veriparse/passes/transformations/deadcode_elimination.hpp>
#include <veriparse/passes/transformations/package_inliner.hpp>
#include <veriparse/passes/transformations/name_resolution.hpp>
#include <veriparse/passes/transformations/default_resolution.hpp>
#include <veriparse/passes/transformations/wire_split.hpp>
#include <veriparse/passes/transformations/variable_folding.hpp>
#include <veriparse/version.hpp>

#include <boost/program_options.hpp>
#include <boost/filesystem.hpp>
#include <fstream>
#include <iostream>
#include <sstream>

#include <string>
#include <cstdint>
#include <set>
#include <functional>

static void show_usage(char const *const progname,
                       boost::program_options::options_description const &desc)
{
    boost::filesystem::path p(progname);
    std::cout << "Usage: " << p.filename().string() << " [options] verilog-file [verilog-file ...]"
              << std::endl;
    std::cout << desc << std::endl;
}

static int veriflat(int argc, char *argv[])
{
    //---------------------------------------------------------
    // Set seed
    //---------------------------------------------------------

    Veriparse::Passes::Analysis::UniqueDeclaration::seed(0);

    //---------------------------------------------------------
    // Parse command line
    //---------------------------------------------------------

    Config config;

    boost::program_options::options_description options("options");
    options.add_options()("help,h", "Produce help message")("version,v",
                                                            "Show the version and exit")(
        "output,o", boost::program_options::value<std::string>(&config.output)->required(),
        "output")(
        "top-module,t", boost::program_options::value<std::string>(&config.top_module)->required(),
        "top-module")("param-map,p", boost::program_options::value<std::string>(&config.param_map),
                      "YAML parameter map")(
        "deadcode-end,e", boost::program_options::bool_switch(&config.deadcode_at_end),
        "Remove deadcode after flatten pass")(
        "deadcode-during,d", boost::program_options::bool_switch(&config.deadcode_during_flatten),
        "Remove deadcode during flatten pass")(
        "fsm", boost::program_options::bool_switch(&config.fsm_elaboration),
        "Compile (* veriparse_fsm *) processes into explicit machines, each "
        "instance at its own parameters")(
        "fsm-merge", boost::program_options::bool_switch(&config.fsm_merge),
        "With --fsm, merge the equivalent states of each machine")(
        "fsm-state-attribute",
        boost::program_options::value<std::string>(&config.fsm_state_attribute),
        "With --fsm, put an attribute on the state registers, such as fsm_encoding = \"none\"")(
        "suffix", boost::program_options::value<std::string>(&config.suffix)->default_value(""),
        "Append to the emitted module's name, so the output can sit beside "
        "its source in one testbench")("sv", boost::program_options::bool_switch(&config.sv_mode),
                                       "Enable SystemVerilog mode")(
        "include-dir,I",
        boost::program_options::value<std::vector<std::string>>(&config.include_dirs),
        "Add directory to `include search path (repeatable)")(
        "define,D", boost::program_options::value<std::vector<std::string>>(&config.defines),
        "Predefine a macro as NAME or NAME=BODY (repeatable)")(
        "undef,U", boost::program_options::value<std::vector<std::string>>(&config.undefs),
        "Cancel a predefine NAME (repeatable)")(
        "seed,s", boost::program_options::value<std::uint64_t>(&config.seed)->default_value(0),
        "Seed value")(
        "max-unroll-iterations",
        boost::program_options::value<std::int64_t>(&config.max_unroll_iterations)
            ->default_value(
                Veriparse::Passes::Transformations::VariableFolding::default_max_unroll_iterations),
        "Leave a loop of more iterations as written, with a warning")(
        "log", boost::program_options::value<std::string>(&config.log_file),
        "Log to FILE instead of stderr");

    boost::program_options::options_description hidden("positional");
    hidden.add_options()("verilog-file",
                         boost::program_options::value<std::vector<std::string>>(&config.inputs),
                         "verilog file");

    boost::program_options::options_description desc;
    desc.add(options);

    boost::program_options::options_description desc_all;
    desc_all.add(desc).add(hidden);

    boost::program_options::positional_options_description pos;
    pos.add("verilog-file", -1);

    boost::program_options::variables_map vm;

    // A malformed command line -- an unknown option, a missing or invalid
    // value -- throws here, before the logger is set up: report it on stderr
    // with the usage and exit 1 instead of letting the exception abort.
    try {
        boost::program_options::store(boost::program_options::command_line_parser(argc, argv)
                                          .options(desc_all)
                                          .positional(pos)
                                          .run(),
                                      vm);
    } catch(std::exception &e) {
        std::cerr << "error: " << e.what() << std::endl;
        show_usage(argv[0], desc);
        return 1;
    }

    //---------------------------------------------------------
    // Prepare logger: --log FILE captures the log into FILE; with no
    // --log the records go to the console (stderr). Read from vm
    // directly (not the notify()-bound config.log_file) so logging is
    // ready before the notify() below can raise — and log its errors.
    //---------------------------------------------------------

    if(!setup_logging(vm.count("log") ? vm["log"].as<std::string>() : std::string())) {
        return 1;
    }

    if(vm.count("help")) {
        show_usage(argv[0], desc);
        return 0;
    }

    if(vm.count("version")) {
        std::cout << Veriparse::Version::get_version() << "\n"
                  << Veriparse::Version::get_sha1() << std::endl;
        return 0;
    }

    try {
        boost::program_options::notify(vm);
    } catch(std::exception &e) {
        LOG_ERROR << e.what();
        show_usage(argv[0], desc);
        return 1;
    } catch(...) {
        LOG_ERROR << "Unknown error!";
        show_usage(argv[0], desc);
        return 1;
    }

    if(vm.count("verilog-file") == 0) {
        LOG_ERROR << "missing verilog file";
        show_usage(argv[0], desc);
        return 1;
    }

    LOG_INFO << "Veriparse version: " << Veriparse::Version::get_version() << " - "
             << Veriparse::Version::get_sha1();

    LOG_INFO << "Command line: " << config;

    if(config.max_unroll_iterations < 1) {
        LOG_ERROR << "--max-unroll-iterations must be at least 1";
        return 1;
    }
    Veriparse::Passes::Transformations::VariableFolding::set_max_unroll_iterations(
        static_cast<unsigned long>(config.max_unroll_iterations));

    //---------------------------------------------------------
    // Per-file compilation units: preprocess + parse each input file on its own
    // (macros do not flow across files), so each file is one compilation unit.
    // Input already processed by another preprocessor (e.g. iverilog -E) still
    // round-trips through veripp untouched.
    //---------------------------------------------------------

    Veriparse::Parser::PreprocessorOptions opts;
    opts.sv_mode = config.sv_mode;
    opts.include_dirs = config.include_dirs;
    opts.defines = config.defines;
    opts.undefs = config.undefs;

    std::vector<Veriparse::AST::Node::Ptr> sources;
    for(const auto &input : config.inputs) {
        std::stringstream preprocessed;
        Veriparse::Parser::Preprocessor pp;
        pp.apply(opts);
        if(pp.preprocess(input, preprocessed) != 0) {
            LOG_ERROR << "preprocessing failed for " << input;
            return 1;
        }
        Veriparse::Parser::Verilog verilog;
        verilog.set_sv_mode(config.sv_mode);
        // A lexer error (an invalid `timescale, an unexpected character)
        // fails the parse but still leaves a tree: the status decides.
        const int parsed = verilog.parse(preprocessed);
        auto source = verilog.get_source();
        if(parsed != 0 || !source) {
            LOG_ERROR << "parsing failed for " << input;
            return 1;
        }
        sources.push_back(source);
    }

    //---------------------------------------------------------
    // Resolve SystemVerilog packages/imports across the units (collect then
    // resolve each unit in command-line order, §26.3), making every module
    // self-contained before flattening. Packages are global across files; a
    // top-level import is visible only within its own file.
    //---------------------------------------------------------

    if(Veriparse::Passes::Transformations::PackageInliner().run_units(sources) != 0) {
        LOG_ERROR << "package/import resolution failed";
        return 1;
    }

    //---------------------------------------------------------
    // Resolve names across the self-contained design: re-tag the neutral
    // nodes the parser deferred (statement calls, interface instances and
    // ports, casts, type() operands) from what each name declares.
    //---------------------------------------------------------

    if(Veriparse::Passes::Transformations::NameResolution().run_design(sources) != 0) {
        LOG_ERROR << "name resolution failed";
        return 1;
    }

    //---------------------------------------------------------
    // Resolve the implicit defaults the parser recorded as-written: implicit
    // data types become logic (SystemVerilog mode), implicit nets take the
    // prevailing `default_nettype, and the IEEE 1800-2017 §23.2.2.3 port
    // direction/kind defaults are applied. After this, a declaration's type,
    // net kind and direction are explicit for every downstream pass.
    //---------------------------------------------------------

    if(Veriparse::Passes::Transformations::DefaultResolution(config.sv_mode).run_design(sources) !=
       0) {
        LOG_ERROR << "implicit-default resolution failed";
        return 1;
    }

    //---------------------------------------------------------
    // Reject constructs outside the synthesizable RTL subset (e.g. virtual
    // interfaces, IEEE 1800-2017 §25.9) before flattening: the transformation
    // passes below only model synthesizable RTL. Runs after name resolution so
    // promoted interface types are visible. The rules in force are
    // mode-independent — the check passes a marked process's edge waits — so
    // the input verdict holds under --fsm too; a future rule that a marked
    // input may legitimately trip must gate itself on the mode, not this call.
    //---------------------------------------------------------

    if(Veriparse::Passes::Analysis::SynthesizableCheck::check(sources) != 0) {
        LOG_ERROR << "design uses non-synthesizable constructs";
        return 1;
    }

    //---------------------------------------------------------
    // Create a map of all modules, merged across every unit.
    //---------------------------------------------------------

    Veriparse::Passes::Analysis::Module::ModulesMap modules_map;
    Veriparse::Passes::Analysis::Module::InterfacesMap interfaces_map;

    for(const auto &source : sources) {
        if(Veriparse::Passes::Analysis::Module::get_module_dictionary(source, modules_map) != 0) {
            return 1;
        }
        if(Veriparse::Passes::Analysis::Module::get_interface_dictionary(source, interfaces_map) !=
           0) {
            return 1;
        }
    }

    if(interfaces_map.count(config.top_module) != 0) {
        LOG_ERROR << "top module " << config.top_module << " is an interface";
        return 1;
    }

    if(modules_map.count(config.top_module) == 0) {
        LOG_ERROR << "module " << config.top_module << " not found";
        return 1;
    }

    auto module = modules_map[config.top_module];

    //---------------------------------------------------------
    // The mark is never skipped in silence (ADR-0014 §2): without --fsm a
    // marked process flattens as-is — attribute included, so a downstream
    // verilower still sees it — and the note points at the flag that
    // compiles it here.
    //---------------------------------------------------------

    if(config.fsm_merge && !config.fsm_elaboration) {
        LOG_ERROR << "--fsm-merge needs --fsm: no machine is compiled without it";
        return 1;
    }
    if(!config.fsm_state_attribute.empty() && !config.fsm_elaboration) {
        LOG_ERROR << "--fsm-state-attribute needs --fsm: no machine is compiled without it";
        return 1;
    }

    if(!config.fsm_elaboration) {
        for(const auto &elt : modules_map) {
            if(Veriparse::Passes::Analysis::Module::has_veriparse_fsm_mark(elt.second)) {
                LOG_INFO << "module '" << elt.first << "' carries (* veriparse_fsm *) "
                         << "processes: flattened as-is — pass --fsm to compile them "
                         << "into explicit machines";
            }
        }
    }

    //---------------------------------------------------------
    // Prepare parameter overloading
    //---------------------------------------------------------

    bool overloaded;
    Veriparse::AST::ParamArg::ListPtr param_args =
        overload_parameters(config.param_map, config.sv_mode, overloaded);
    if(!overloaded) {
        return 1;
    }
    if(!check_parameter_names(param_args, module)) {
        return 1;
    }

    //---------------------------------------------------------
    // Flatten the selected module
    //---------------------------------------------------------

    Veriparse::Passes::Transformations::FsmOptions fsm_options;
    fsm_options.merge = config.fsm_merge;
    if(!parse_state_attribute(config.fsm_state_attribute, config.sv_mode,
                              fsm_options.state_attributes)) {
        return 1;
    }
    Veriparse::Passes::Transformations::ModuleFlattener flattener(
        param_args, modules_map, config.deadcode_during_flatten, interfaces_map,
        config.fsm_elaboration, nullptr, fsm_options);
    if(flattener.run(module) != 0) {
        LOG_ERROR << "flattening failed";
        return 1;
    }

    //---------------------------------------------------------
    // Under --fsm the subset check runs again, on what the lowering emitted
    // (ADR-0014, verilower's placement) — and §2's never-silent rule covers
    // the module the flattening could not reach: a marked module the top
    // never instantiates was not compiled, and the warning names its own run.
    //---------------------------------------------------------

    if(config.fsm_elaboration) {
        std::vector<Veriparse::AST::Node::Ptr> compiled;
        compiled.push_back(module);
        if(Veriparse::Passes::Analysis::SynthesizableCheck::check(compiled) != 0) {
            LOG_ERROR << "flattened output uses non-synthesizable constructs";
            return 1;
        }

        std::set<std::string> instantiated;
        std::function<void(const Veriparse::Passes::Transformations::ModuleFlattener::TreeNode *)>
            collect =
                [&](const Veriparse::Passes::Transformations::ModuleFlattener::TreeNode *tree) {
                    if(!tree) {
                        return;
                    }
                    instantiated.insert(tree->get_value().first);
                    for(const auto &child : tree->get_children()) {
                        collect(child.get());
                    }
                };
        const auto &tree = flattener.get_instance_tree();
        collect(tree.get());

        for(const auto &elt : modules_map) {
            if(elt.first == config.top_module || instantiated.count(elt.first) != 0) {
                continue;
            }
            if(Veriparse::Passes::Analysis::Module::has_veriparse_fsm_mark(elt.second)) {
                LOG_WARNING << "module '" << elt.first << "' carries (* veriparse_fsm *) "
                            << "processes but is not instantiated under '" << config.top_module
                            << "': not compiled — flatten it as its own top "
                            << "(veriflat --fsm -t " << elt.first << ")";
            }
        }
    }

    //---------------------------------------------------------
    // Extra deadcode elimination pass
    //---------------------------------------------------------

    if(config.deadcode_at_end) {
        Veriparse::Passes::Transformations::DeadcodeElimination deadcode_elim;
        deadcode_elim.run(module);
    }

    //---------------------------------------------------------

    //---------------------------------------------------------
    // Wire split: separate inline wire declarations from assignments
    //---------------------------------------------------------

    {
        Veriparse::Passes::Transformations::WireSplit wire_split;
        wire_split.run(module);
    }

    //---------------------------------------------------------
    // The result must be self-contained (ADR-0021): a name, a type or a
    // non-constant size a pass left behind fails the run instead of
    // reaching the output file.
    //---------------------------------------------------------

    if(Veriparse::Passes::Analysis::OutputCheck::check(module) != 0) {
        LOG_ERROR << "the flattened module is not self-contained: no output written";
        return 1;
    }

    // Write the result into the output file, renamed on request: the
    // differential cosim of ADR-0014 §11 puts the flattened module beside
    // its own source in one testbench, which needs distinct names.
    //---------------------------------------------------------

    if(!config.suffix.empty()) {
        const auto &module_node = Veriparse::AST::cast_to<Veriparse::AST::Module>(module);
        module_node->set_name(module_node->get_name() + config.suffix);
    }

    const std::string str = Veriparse::Generators::VerilogGenerator().render(module);
    if(!write_output_file(config.output, str + "\n")) {
        return 1;
    }

    return 0;
}

int main(int argc, char *argv[])
{
    try {
        return veriflat(argc, argv);
    } catch(const Veriparse::Passes::Transformations::IllegalExpression &) {
        // The expression was reported where it stands.
        return 1;
    }
}
