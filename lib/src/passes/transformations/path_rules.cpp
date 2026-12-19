// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/path_rules.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

const std::vector<PathVerdict> path_verdicts = {
    PathVerdict::not_of_the_module,
    PathVerdict::declaration,
    PathVerdict::return_value,
    PathVerdict::generate_block,
    PathVerdict::process_block,
    PathVerdict::own_block,
    PathVerdict::into_procedural_code,
    PathVerdict::member_of_a_process_local,
    PathVerdict::hidden_in_unnamed_generate,
    PathVerdict::instance_generate_block,
    PathVerdict::instance_declaration,
    PathVerdict::instance_procedural_code,
    PathVerdict::instance_hidden_in_unnamed_generate,
    PathVerdict::instance_member,
    PathVerdict::instance_unknown,
};

bool is_refused(PathVerdict verdict)
{
    switch(verdict) {
    case PathVerdict::not_of_the_module:
    case PathVerdict::declaration:
    case PathVerdict::return_value:
    case PathVerdict::generate_block:
    case PathVerdict::process_block:
    case PathVerdict::own_block:
    case PathVerdict::instance_generate_block:
    case PathVerdict::instance_declaration:
        return false;
    case PathVerdict::into_procedural_code:
    case PathVerdict::member_of_a_process_local:
    case PathVerdict::hidden_in_unnamed_generate:
    case PathVerdict::instance_procedural_code:
    case PathVerdict::instance_hidden_in_unnamed_generate:
    case PathVerdict::instance_member:
    case PathVerdict::instance_unknown:
        return true;
    }
    return true;
}

PathVerdict judge_instance_label(const ScopeResolution::Renamed &record, const std::string &path,
                                 bool declared, bool variable)
{
    const auto block = record.find(path);
    if(block != record.end()) {
        if(block->second.hidden) {
            return PathVerdict::instance_hidden_in_unnamed_generate;
        }
        return block->second.procedural ? PathVerdict::instance_procedural_code
                                        : PathVerdict::instance_generate_block;
    }
    if(declared) {
        return variable ? PathVerdict::instance_member : PathVerdict::instance_declaration;
    }
    return PathVerdict::instance_unknown;
}

std::string path_error(PathVerdict verdict, const std::string &written, const std::string &name,
                       const std::string &instance)
{
    const std::string reference = "hierarchical reference '" + written + "'";
    switch(verdict) {
    case PathVerdict::into_procedural_code:
        return reference +
               " goes into a subroutine, or into a block of a process by more than its label, "
               "which is not supported: declare what it reads in the module or in a generate "
               "block";
    case PathVerdict::member_of_a_process_local:
        return "hierarchical reference to a member of '" + name +
               "', declared in a block of a process, which is not supported: read the member "
               "in that block, or declare '" +
               name + "' in the module or in a generate block";
    case PathVerdict::hidden_in_unnamed_generate:
        return reference + ": '" + name +
               "' is declared in a generate block without a name, and nothing outside that "
               "block can name it (IEEE 1800-2017 §27.6): give the generate block a name";
    case PathVerdict::instance_procedural_code:
        return reference + " goes into a block of a process or into a subroutine of instance '" +
               instance +
               "', which is not supported: declare what it reads in the module or in a generate "
               "block";
    case PathVerdict::instance_hidden_in_unnamed_generate:
        return reference + ": '" + name +
               "' is declared in a generate block without a name of instance '" + instance +
               "', and nothing outside that block can name it (IEEE 1800-2017 §27.6): give the "
               "generate block a name";
    case PathVerdict::instance_member:
        return reference + " reads a member of '" + name + "' of instance '" + instance +
               "', which is not supported: read the whole of '" + name +
               "', or the member in the module that declares it";
    case PathVerdict::instance_unknown:
        return reference + ": instance '" + instance + "' declares no '" + name + "'";
    default:
        return std::string();
    }
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
