// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_PATH_RULES
#define VERIPARSE_PASSES_TRANSFORMATIONS_PATH_RULES

#include <veriparse/passes/transformations/scope_resolution.hpp>

#include <string>
#include <vector>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * @brief What a hierarchical path is (ADR-0030 §2 and §3): the forms that
 * are read, and each reason one is refused.
 *
 * This is the one statement of the rule. ScopeResolution gives a verdict to
 * a path written in the module it resolves; ModuleFlattener gives one to
 * each label that follows an instance, from the record ScopeResolution left
 * of that instance's module. Both report a refusal through path_error().
 */
enum class PathVerdict
{
    // --- Written in the module that declares what it reads: read ---

    /// No label of the module starts it (an instance, an interface port, a
    /// name of another module): left to the pass that knows that name.
    not_of_the_module,
    /// The labels end on a declaration of the module or of a generate block
    /// (a structure, an instance): what follows is a member of it, or a
    /// name of the instance (`s.hi`, `g.s.hi`, `u.x`).
    declaration,
    /// Inside a function, its name and a member of the value it returns
    /// (`f.field`), for a return type that has members or is not known yet.
    return_value,
    /// Through generate blocks only (`g.w`, `g.h.w`, `top.g.w`).
    generate_block,
    /// By the one label of the block of a process, beside that process
    /// (`p.t`).
    process_block,
    /// Written inside the block it names (`blk.t`, `blk.s.hi` in `blk`): it
    /// becomes the name of the local.
    own_block,

    // --- Written in the module that declares what it reads: refused ---

    /// Into a subroutine (`put.v`, `f.t`), or into a block of a process by
    /// more than its label (`p.blk.t`, `g.p.t`, `top.p.t`). Legal by IEEE
    /// 1800-2017 §23.6; Vivado reads none of them.
    into_procedural_code,
    /// A member of a structure declared in a block of a process, read by
    /// the label of that block from outside it (`p.s.hi`).
    member_of_a_process_local,
    /// To a block or a subroutine declared in a generate block without a
    /// name, from outside that block (§27.6).
    hidden_in_unnamed_generate,

    // --- A label after an instance, from another module: read ---

    /// A generate block of the instance, at that path (`u.g.w`).
    instance_generate_block,
    /// A declaration of the instance that is no variable, such as an
    /// instance it keeps: what follows belongs to it.
    instance_declaration,

    // --- A label after an instance, from another module: refused ---

    /// A block of a process or a subroutine of the instance (`u.blk.t`,
    /// `u.put.v`).
    instance_procedural_code,
    /// A block or a subroutine declared in a generate block without a name
    /// of the instance (§27.6).
    instance_hidden_in_unnamed_generate,
    /// A variable of the instance: what follows is a member of a structure,
    /// which is a vector once its module is resolved (`u.s.hi`).
    instance_member,
    /// Nothing the instance declares at that path, such as the label of a
    /// block that sits deeper (`u.p.t` for `u.g.p.t`).
    instance_unknown,
};

/// Every verdict.
extern const std::vector<PathVerdict> path_verdicts;

/// Whether a path with that verdict is refused.
bool is_refused(PathVerdict verdict);

/**
 * @brief The verdict for a label that follows an instance.
 *
 * @param record what ScopeResolution left of the instance's module
 * @param path the labels after the instance so far, as written, each
 * followed by a dot
 * @param declared the label names a declaration of the instance
 * @param variable that declaration is a variable or a net
 */
PathVerdict judge_instance_label(const ScopeResolution::Renamed &record, const std::string &path,
                                 bool declared, bool variable);

/**
 * @brief The error for a refused path.
 *
 * @param written the path as written
 * @param name the label or the declaration the verdict is about
 * @param instance the instance the path goes through, if any
 */
std::string path_error(PathVerdict verdict, const std::string &written, const std::string &name,
                       const std::string &instance = std::string());

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
