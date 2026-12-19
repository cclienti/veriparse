// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "config.hpp"
#include "tool_output.hpp"

#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/preprocessor.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/transformations/module_obfuscator.hpp>
#include <veriparse/version.hpp>

#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <fstream>
#include <iostream>
#include <sstream>

#include <string>

static void show_usage(char const *const progname,
                       boost::program_options::options_description const &desc)
{
    boost::filesystem::path p(progname);
    std::cout << "Usage: " << p.filename().string() << " [options] verilog-file" << std::endl;
    std::cout << desc << std::endl;
}

static int veriobf(int argc, char *argv[])
{
    //---------------------------------------------------------
    // Parse command line
    //---------------------------------------------------------

    Config config;

    boost::program_options::options_description options("options");
    options.add_options()("help,h", "Produce help message")("version,v",
                                                            "Show the version and exit")(
        "output,o", boost::program_options::value<std::string>(&config.output)->required(),
        "Output file")(
        "id-length,l",
        boost::program_options::value<std::uint64_t>(&config.identifier_length)->default_value(16),
        "Maximum length of obfuscated indentifiers")(
        "hash,a", boost::program_options::bool_switch(&config.hash),
        "Use hashed identifiers instead of random ones")(
        "sv", boost::program_options::bool_switch(&config.sv_mode), "Enable SystemVerilog mode")(
        "include-dir,I",
        boost::program_options::value<std::vector<std::string>>(&config.include_dirs),
        "Add directory to `include search path (repeatable)")(
        "define,D", boost::program_options::value<std::vector<std::string>>(&config.defines),
        "Predefine a macro as NAME or NAME=BODY (repeatable)")(
        "undef,U", boost::program_options::value<std::vector<std::string>>(&config.undefs),
        "Cancel a predefine NAME (repeatable)")(
        "seed,s", boost::program_options::value<std::uint64_t>(&config.seed)->default_value(0),
        "Seed value")("log", boost::program_options::value<std::string>(&config.log_file),
                      "Log to FILE instead of stderr");

    boost::program_options::options_description hidden("positional");
    hidden.add_options()("verilog-file", boost::program_options::value<std::string>(&config.input),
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
    // Prepare logger: --log FILE captures the log into FILE; otherwise
    // records go to stderr. Read vm directly so logging is ready before
    // the notify() below can raise.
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

    //---------------------------------------------------------
    // Set seed
    //---------------------------------------------------------

    Veriparse::Passes::Analysis::UniqueDeclaration::seed(config.seed);

    //---------------------------------------------------------
    // Preprocess the input into an in-memory stream.
    // Backward-compatible: input that has already been processed
    // by another preprocessor (e.g. iverilog -E) round-trips
    // through veripp untouched.
    //---------------------------------------------------------

    std::stringstream preprocessed;
    {
        Veriparse::Parser::PreprocessorOptions opts;
        opts.sv_mode = config.sv_mode;
        opts.include_dirs = config.include_dirs;
        opts.defines = config.defines;
        opts.undefs = config.undefs;
        Veriparse::Parser::Preprocessor pp;
        pp.apply(opts);
        if(pp.preprocess(config.input, preprocessed) != 0) {
            LOG_ERROR << "preprocessing failed";
            return 1;
        }
    }

    //---------------------------------------------------------
    // Create a map of all modules
    //---------------------------------------------------------

    Veriparse::Passes::Analysis::Module::ModulesMap modules_map;

    Veriparse::Parser::Verilog verilog;
    verilog.set_sv_mode(config.sv_mode);
    // A lexer error (an invalid `timescale, an unexpected character) fails
    // the parse but still leaves a tree: the status decides.
    const int parsed = verilog.parse(preprocessed);
    auto source = verilog.get_source();
    if(parsed != 0 || !source) {
        LOG_ERROR << "failed to parse " << config.input;
        return 1;
    }
    Veriparse::Passes::Analysis::Module::get_module_dictionary(source, modules_map);

    //---------------------------------------------------------
    // Obfuscate all modules
    //---------------------------------------------------------

    for(const auto &module : modules_map) {
        Veriparse::Passes::Transformations::ModuleObfuscator obfuscator(config.identifier_length,
                                                                        config.hash);
        if(obfuscator.run(module.second) != 0) {
            LOG_ERROR << "failed to obfuscate module '" << module.first << "'";
            return 1;
        }
    }

    //---------------------------------------------------------
    // Write the result into the output file
    //---------------------------------------------------------

    std::string text;
    for(const auto &module : modules_map) {
        text += Veriparse::Generators::VerilogGenerator().render(module.second) + "\n";
    }
    if(!write_output_file(config.output, text)) {
        return 1;
    }

    return 0;
}

int main(int argc, char *argv[])
{
    try {
        return veriobf(argc, argv);
    } catch(const Veriparse::Passes::Transformations::IllegalExpression &) {
        // The expression was reported where it stands.
        return 1;
    }
}
