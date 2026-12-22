// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERILOWER_CONFIG_HPP
#define VERILOWER_CONFIG_HPP

#include <vector>
#include <ostream>
#include <sstream>
#include <string>
#include <cstdint>

struct Config
{
    std::vector<std::string> inputs;
    std::vector<std::string> include_dirs;
    std::vector<std::string> defines;
    std::vector<std::string> undefs;
    std::string output;
    std::string top_module;
    std::string param_map;           ///< YAML map overriding/keeping top-module parameters
    std::string fsm_state_attribute; ///< attributes of the state registers (ADR-0014 §10)
    std::string suffix;              ///< appended to the emitted module's name
    std::string log_file;            ///< empty: log to console (stderr); else log to this file
    std::string state_map;           ///< §10.2 JSON path; empty: <output>.fsm.json
    std::string fsm_dot;             ///< graphviz view of the machines; empty: not written
    bool fsm_dot_values{false};      ///< label dot edges with the register updates too
    bool fsm_merge{false}; ///< fold the equivalent states of each machine (ADR-0014 §10.4)
    bool sv_mode{false};
    std::uint64_t seed;
    std::int64_t max_unroll_iterations; ///< cap on the iterations of an unrolled loop
};

static inline std::ostream &operator<<(std::ostream &os, const Config &config)
{
    std::stringstream ss;
    for(int i = config.inputs.size() - 1; i >= 0; i--) {
        ss << "'" << config.inputs[i] << "'";
        if(i != 0) {
            ss << ", ";
        }
    }

    os << "{"
       << "inputs: [" << ss.str() << "], "
       << "output: '" << config.output << "', "
       << "top_module: '" << config.top_module << "', "
       << "param_map: '" << config.param_map << "', "
       << "log_file: '" << config.log_file << "', "
       << "seed: " << config.seed << ", "
       << "max_unroll_iterations: " << config.max_unroll_iterations << "}";

    return os;
}

#endif
