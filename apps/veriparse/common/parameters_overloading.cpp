// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include "parameters_overloading.hpp"

#include <veriparse/logger/logger.hpp>
#include <veriparse/parser/verilog.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/passes/analysis/module.hpp>

#include <yaml-cpp/yaml.h>

#include <sstream>

Veriparse::AST::ParamArg::ListPtr overload_parameters(const std::string &parameters_string,
                                                      bool sv_mode, bool &success)
{
    YAML::Node node;

    try {
        node = YAML::Load(parameters_string);
    } catch(const std::exception &e) {
        LOG_ERROR << "could not read parameters from command line";
        success = false;
        return nullptr;
    }

    Veriparse::AST::ParamArg::ListPtr param_args;

    if(!node.IsNull()) {
        if(node.IsMap()) {
            std::stringstream ssparams;
            // Names the option as the file a syntax error is in.
            ssparams << "`line 1 \"--param-map\" 0\nmodule params;";
            for(auto param : node) {
                if(param.second.IsScalar()) {
                    // The scalar as written: streaming the node would quote a
                    // value YAML cannot leave plain, such as '1.
                    ssparams << "parameter " << param.first.Scalar() << " = "
                             << param.second.Scalar() << ";";
                } else if(param.second.IsNull()) {
                    ssparams << "parameter " << param.first << ";";
                } else {
                    LOG_ERROR << "Command line parameter " << param.first << " is not scalar";
                    success = false;
                    return nullptr;
                }
            }
            ssparams << "endmodule";

            Veriparse::Parser::Verilog verilog;
            verilog.set_sv_mode(sv_mode);
            if(verilog.parse(ssparams) != 0 || !verilog.get_source()) {
                LOG_ERROR << "could not parse the command-line parameter map "
                          << "as parameter declarations";
                success = false;
                return nullptr;
            }
            auto params =
                Veriparse::Passes::Analysis::Module::get_parameter_nodes(verilog.get_source());

            if(params && params->size() != 0) {
                param_args = std::make_shared<Veriparse::AST::ParamArg::List>();
                for(auto param : *params) {
                    auto name = param->get_name();
                    auto rvalue = param->get_value();
                    Veriparse::AST::Rvalue::Ptr value;

                    if(rvalue) {
                        value = Veriparse::AST::cast_to<Veriparse::AST::Rvalue>(rvalue);
                        LOG_INFO << "Overloading parameter: " << name << " = "
                                 << Veriparse::Generators::VerilogGenerator().render(value);
                    } else {
                        LOG_INFO << "Keeping parameter " << name;
                    }

                    param_args->push_back(std::make_shared<Veriparse::AST::ParamArg>(value, name));
                }
            }
        } else {
            LOG_ERROR << "Parameters from the command line are not in a map";
            success = false;
            return nullptr;
        }
    }

    success = true;
    return param_args;
}

bool check_parameter_names(const Veriparse::AST::ParamArg::ListPtr &param_args,
                           const Veriparse::AST::Node::Ptr &module)
{
    if(!param_args) {
        return true;
    }

    const auto &declared = Veriparse::Passes::Analysis::Module::get_parameter_nodes(module);

    bool ok = true;
    for(const auto &arg : *param_args) {
        bool found = false;
        if(declared) {
            for(const auto &param : *declared) {
                if(param->get_name() == arg->get_name()) {
                    found = true;
                    break;
                }
            }
        }
        if(!found) {
            LOG_ERROR << "parameter '" << arg->get_name()
                      << "' from the command line is not declared by the top module";
            ok = false;
        }
    }

    return ok;
}
