// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/module_flattener.hpp>
#include <veriparse/passes/transformations/resolve_module.hpp>
#include <veriparse/passes/transformations/annotate_declaration.hpp>
#include <veriparse/passes/transformations/annotate_scope.hpp>
#include <veriparse/passes/transformations/expression_evaluation.hpp>
#include <veriparse/passes/analysis/instance.hpp>
#include <veriparse/passes/analysis/module.hpp>
#include <veriparse/generators/verilog_generator.hpp>
#include <veriparse/logger/logger.hpp>

#include <boost/algorithm/string/join.hpp>

#include <algorithm>
#include <cctype>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

class InstTreeNode : public Misc::TreeNode<std::pair<std::string, std::string>>
{
public:
    InstTreeNode(const std::string &module, const std::string &instance)
        : TreeNode(std::make_pair(module, instance))
    {
    }

    using Renames = std::map<std::string, std::string>;

    /**
     * @brief Copy the tree with the names each instance recorded.
     */
    Ptr clone() const final
    {
        auto node = std::make_unique<InstTreeNode>(get_value().first, get_value().second);
        node->m_names = m_names;
        node->m_scopes = m_scopes;
        node->m_dissolved = m_dissolved;
        node->m_ambiguous = m_ambiguous;
        node->m_locals = m_locals;
        node->m_variables = m_variables;
        for(const auto &child : get_children()) {
            node->push_child(child->clone());
        }
        return node;
    }

    /**
     * @brief Record what the instance's module declares: each declaration
     * and each block label, as written in that module, against the name it
     * has in the enclosing module.
     *
     * A name the instance took over from one of its own instances belongs
     * to that instance and is left out.
     */
    void set_names(const Renames &names, const Renames &scopes)
    {
        std::set<std::string> inherited;
        collect_inherited(inherited);
        m_names.clear();
        m_scopes.clear();
        for(const auto &name : names) {
            if(inherited.count(name.first) == 0) {
                m_names.insert(name);
            }
        }
        for(const auto &scope : scopes) {
            if(inherited.count(scope.first) == 0) {
                m_scopes.insert(scope);
            }
        }
    }

    /**
     * @brief Follow a renaming of the enclosing module: every recorded name
     * of the subtree that @p names or @p scopes renames takes its new name.
     */
    void rename(const Renames &names, const Renames &scopes)
    {
        for(auto &entry : m_names) {
            const auto renamed = names.find(entry.second);
            if(renamed != names.end()) {
                entry.second = renamed->second;
            }
        }
        for(auto &entry : m_scopes) {
            const auto renamed = scopes.find(entry.second);
            if(renamed != scopes.end()) {
                entry.second = renamed->second;
            }
        }
        rename_children(names, scopes);
    }

    void rename_children(const Renames &names, const Renames &scopes)
    {
        for(const auto &child : get_children()) {
            static_cast<InstTreeNode *>(child.get())->rename(names, scopes);
        }
    }

    using Dissolved = std::map<std::string, Renames>;

    /**
     * @brief Record the generate blocks dissolved when the instance's
     * module was resolved: block name → the name each of its declarations
     * has in that module; and the block names dissolved more than once.
     */
    void set_dissolved(const Dissolved &dissolved, const std::set<std::string> &ambiguous)
    {
        m_dissolved = dissolved;
        m_ambiguous = ambiguous;
    }

    /**
     * @brief Record the names that the declarations of the blocks and of the
     * subroutines were given when the instance's module was resolved.
     */
    void set_locals(const ScopeResolution::Renamed &locals) { m_locals = locals; }

    /**
     * @return the label the module has for the generate block at @p path,
     * written @p label; empty when two blocks have that path.
     */
    std::string block_label(const std::string &path, const std::string &label) const
    {
        const auto block = m_locals.find(path);
        return block == m_locals.end() ? label : block->second.label;
    }

    /// The variables and the nets of the instance's module, by the name the
    /// module gives them.
    void set_variables(const std::vector<std::string> &names)
    {
        m_variables.insert(names.begin(), names.end());
    }

    bool is_variable(const std::string &name) const { return m_variables.count(name) != 0; }

    /// Whether the module has a block or a subroutine at @p path.
    bool has_block(const std::string &path) const { return m_locals.count(path) != 0; }

    /// Whether @p path names what is declared in a generate block without a
    /// name, which no path reaches.
    bool is_hidden(const std::string &path) const
    {
        const auto block = m_locals.find(path);
        return block != m_locals.end() && block->second.hidden;
    }

    /// Whether @p path names a block of a process or a subroutine.
    bool is_procedural(const std::string &path) const
    {
        const auto block = m_locals.find(path);
        return block != m_locals.end() && block->second.procedural;
    }

    /**
     * @return the name the module has for @p name, declared in the generate
     * block at @p path; empty when two blocks have that path.
     */
    std::string local_name(const std::string &path, const std::string &name) const
    {
        const auto block = m_locals.find(path);
        if(block == m_locals.end()) {
            return name;
        }
        const auto found = block->second.names.find(name);
        return found == block->second.names.end() ? name : found->second;
    }

    const Dissolved &get_dissolved() const { return m_dissolved; }
    const std::set<std::string> &get_ambiguous() const { return m_ambiguous; }

    const Renames &get_names() const { return m_names; }
    const Renames &get_scopes() const { return m_scopes; }

    /**
     * @brief Match the leading labels of a hierarchical name against the
     * instance hierarchy.
     *
     * @param first the position of the label the instance path starts at.
     * @param consumed the number of labels, from there, that name instances.
     * The labels left over, if any, name scopes inside the last instance
     * (a named block, a kept instance).
     * @param error set when the reference names a split instance array but
     * carries a non-constant index, so it cannot be flattened.
     * @return the last instance matched, or nullptr when the first label
     * names no instance.
     */
    const InstTreeNode *match_instances(const AST::HierLabel::ListPtr &labellist, std::size_t first,
                                        std::size_t &consumed, bool &error) const
    {
        consumed = 0;

        const InstTreeNode *node = this;

        for(auto labelit = std::next(labellist->cbegin(), first); labelit != labellist->cend();) {
            bool found = false;

            // An indexed label (u[2].sig) names the scalar split off the
            // instance array (u2): the effective label is name + constant
            // index. A non-constant index cannot name a unique instance; if
            // the label none the less names a split instance array, the
            // reference cannot be flattened and is an error rather than a
            // silent dangling hierarchical reference.
            std::string labelscope = (*labelit)->get_name();
            const AST::Node::Ptr &loop = (*labelit)->get_loop();
            if(loop) {
                mpz_class index;
                if(!ExpressionEvaluation().evaluate_node(loop, index)) {
                    if(names_array_child(node, labelscope)) {
                        error = true;
                    }
                    return nullptr;
                }
                labelscope += index.str();
            }

            for(const auto &child : node->get_children()) {
                if(child->get_value().second == labelscope) {
                    found = true;
                    ++labelit;
                    ++consumed;
                    node = static_cast<const InstTreeNode *>(child.get());
                    break;
                }
            }

            // A label that names no instance ends the instance path: the
            // reference goes on into a scope of the last instance matched.
            if(!found) {
                break;
            }
        }

        return consumed == 0 ? nullptr : node;
    }

    /**
     * @brief True when a child instance is an element `base<index>` of a
     * split instance array — the normalizer names split elements `base` plus
     * a decimal index.
     */
    static bool names_array_child(const InstTreeNode *node, const std::string &base)
    {
        for(const auto &child : node->get_children()) {
            const std::string &name =
                static_cast<const InstTreeNode *>(child.get())->get_value().second;
            if(name.size() > base.size() && name.compare(0, base.size(), base) == 0 &&
               std::all_of(name.begin() + base.size(), name.end(),
                           [](unsigned char c) { return std::isdigit(c) != 0; })) {
                return true;
            }
        }
        return false;
    }

private:
    void collect_inherited(std::set<std::string> &inherited) const
    {
        for(const auto &child : get_children()) {
            const auto *node = static_cast<const InstTreeNode *>(child.get());
            for(const auto &entry : node->m_names) {
                inherited.insert(entry.second);
            }
            for(const auto &entry : node->m_scopes) {
                inherited.insert(entry.second);
            }
            node->collect_inherited(inherited);
        }
    }

    /**
     * @brief return the string "module(instance)".
     */
    std::string print_value() const final
    {
        return get_value().first + "(" + get_value().second + ")";
    }

    /**
     * @brief allocate a new InstTreeNode unique pointer.
     */
    Ptr make_ptr(const std::pair<std::string, std::string> &value) const final
    {
        return std::make_unique<InstTreeNode>(value.first, value.second);
    }

private:
    Renames m_names;
    Renames m_scopes;
    Dissolved m_dissolved;
    std::set<std::string> m_ambiguous;
    ScopeResolution::Renamed m_locals;
    std::set<std::string> m_variables;
};

namespace
{
// @p text as an ECMAScript pattern matching exactly itself.
std::string regex_literal(const std::string &text)
{
    static const std::string special = R"(\^$.|?*+()[]{})";
    std::string result;
    for(const char c : text) {
        if(special.find(c) != std::string::npos) {
            result.push_back('\\');
        }
        result.push_back(c);
    }
    return result;
}

// @p text as a regex replacement yielding exactly itself.
std::string replacement_literal(const std::string &text)
{
    std::string result;
    for(const char c : text) {
        if(c == '$') {
            result.push_back('$');
        }
        result.push_back(c);
    }
    return result;
}
} // namespace

namespace
{
/**
 * Complete the renaming of a module's own hierarchical names. The labels
 * that name a block of the module are already renamed. A label that names
 * a declaration (a kept instance) is renamed here and ends the walk: what
 * follows belongs to another module. A name reached through blocks only is
 * a declaration of the module and is renamed like one.
 *
 * A path may start at the name of the module itself (IEEE 1800-2017 23.8).
 * That label names nothing once the module is flattened and is dropped;
 * @p own_name is empty when the module declares the name itself.
 */
void rename_relative_paths(const AST::Node::Ptr &node,
                           const std::map<std::string, std::string> &names,
                           const std::set<std::string> &blocks, const std::string &own_name)
{
    if(!node) {
        return;
    }

    if(node->is_node_type(AST::NodeType::Identifier)) {
        const auto &identifier = AST::cast_to<AST::Identifier>(node);
        const auto &hier = identifier->get_hier();
        const auto labellist = hier ? hier->get_labellist() : AST::HierLabel::ListPtr();
        if(labellist && !labellist->empty() && !own_name.empty() &&
           labellist->front()->get_name() == own_name && !labellist->front()->get_loop()) {
            labellist->pop_front();
        }
        if(labellist) {
            bool inside = true;
            for(const AST::HierLabel::Ptr &label : *labellist) {
                if(blocks.count(label->get_name()) != 0) {
                    continue;
                }
                const auto decl = names.find(label->get_name());
                if(decl != names.end()) {
                    label->set_name(decl->second);
                }
                inside = false;
                break;
            }
            if(inside) {
                const auto decl = names.find(identifier->get_name());
                if(decl != names.end()) {
                    identifier->set_name(decl->second);
                }
            }
            if(labellist->empty()) {
                identifier->set_hier(nullptr);
            }
        }
    }

    const AST::Node::ListPtr children = node->get_children();
    for(const AST::Node::Ptr &child : *children) {
        rename_relative_paths(child, names, blocks, own_name);
    }
}
} // namespace

ModuleFlattener::ModuleFlattener(const AST::ParamArg::ListPtr &paramlist_inst,
                                 const Analysis::Module::ModulesMap &modules_map,
                                 bool deadcode_elimination,
                                 const Analysis::Module::InterfacesMap &interfaces_map,
                                 bool fsm_elaboration,
                                 ImplicitFsmElaboration::FsmReport *fsm_report,
                                 const FsmOptions &fsm_options)
    : m_paramlist_inst(paramlist_inst), m_modules_map(modules_map),
      m_interfaces_map(interfaces_map), m_deadcode_elimination(deadcode_elimination),
      m_fsm_elaboration(fsm_elaboration), m_fsm_report(fsm_report), m_fsm_options(fsm_options)
{
}

ModuleFlattener::ModuleFlattener(const AST::ParamArg::ListPtr &paramlist_inst,
                                 const Analysis::Module::ModulesMap &modules_map,
                                 std::shared_ptr<const InterfaceElaboration::Design> iface_design,
                                 const Analysis::Module::InterfacesMap &interfaces_map,
                                 bool deadcode_elimination, bool fsm_elaboration,
                                 ImplicitFsmElaboration::FsmReport *fsm_report,
                                 const FsmOptions &fsm_options)
    : m_paramlist_inst(paramlist_inst), m_modules_map(modules_map),
      m_interfaces_map(interfaces_map), m_iface_design(std::move(iface_design)), m_top(false),
      m_deadcode_elimination(deadcode_elimination), m_fsm_elaboration(fsm_elaboration),
      m_fsm_report(fsm_report), m_fsm_options(fsm_options)
{
}

ModuleFlattener::~ModuleFlattener() {}

ModuleFlattener::TreeNode::Ptr ModuleFlattener::get_instance_tree() const
{
    if(m_instance_tree) {
        return m_instance_tree->clone();
    }

    return nullptr;
}

int ModuleFlattener::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    // Prepare the interface design once, at the top-level instance: each
    // interface transplants into a pseudo-module that joins the modules map,
    // so interface instances flatten through the regular per-instance path.
    if(m_top && !m_iface_design) {
        const auto &design = std::make_shared<InterfaceElaboration::Design>();
        if(InterfaceElaboration::prepare(m_interfaces_map, *design)) {
            return 1;
        }
        for(const auto &pseudo : design->pseudo_modules) {
            if(!m_modules_map.emplace(pseudo.first, pseudo.second).second) {
                LOG_ERROR_N(pseudo.second)
                    << "'" << pseudo.first << "' names both a module and an interface";
                return 1;
            }
        }
        m_iface_design = design;
    }

    // The top module cannot have interface ports: no enclosing level exists
    // to own the connected interface instance.
    if(m_top && node->is_node_type(AST::NodeType::Module)) {
        const auto &ports = AST::cast_to<AST::Module>(node)->get_ports();
        if(ports) {
            for(const AST::Port::Ptr &port : *ports) {
                if(Analysis::Module::get_port_interface_type(port)) {
                    LOG_ERROR_N(port)
                        << "top module has an interface port '" << port->get_decl()->get_name()
                        << "'; flatten an enclosing module that owns the "
                        << "interface instance";
                    return 1;
                }
            }
        }
    }

    // Resolve the module
    ResolveModule resolver(m_paramlist_inst, m_modules_map, m_deadcode_elimination,
                           m_fsm_elaboration, m_fsm_report, m_interfaces_map, m_fsm_options);
    if(resolver.run(node)) {
        LOG_ERROR_N(node) << "failed to resolve the module";
        return 1;
    }
    m_dissolved = resolver.dissolved();
    m_ambiguous_blocks = resolver.ambiguous_blocks();
    m_renamed_locals = resolver.renamed_locals();

    // Record the module's interface instances and interface-typed ports:
    // the names its children's interface ports may connect to.
    if(m_iface_design &&
       InterfaceElaboration::collect_scope(node, *m_iface_design, m_scope_symbols)) {
        return 1;
    }

    // Collect all variable types
    const auto &vars = Analysis::Module::get_variable_nodes(node);
    for(const auto &var : *vars) {
        m_var_type_map.emplace(var->get_name(), var);
    }

    // Analysis declarations
    if(Analysis::UniqueDeclaration::analyze(node, m_declared)) {
        LOG_ERROR_N(node) << "failed to analyze declarations";
        return 1;
    }

    // Extract defparams
    if(extract_defparam(node, nullptr)) {
        LOG_ERROR_N(node) << "failed to manage defparams";
        return 1;
    }

    // Flatten
    if(flattener(node, parent)) {
        LOG_ERROR_N(node) << "failed to inline the module";
        return 1;
    }

    // Restore defparams
    if(restore_defparam(node)) {
        LOG_ERROR_N(node) << "failed to restore defparams";
        return 1;
    }

    if(replace_scoped_identifiers(node)) {
        LOG_ERROR_N(node)
            << "failed to replace identifiers that correspond to flattened instance hierarchies";
        return 1;
    }

    return 0;
}

int ModuleFlattener::flattener(const AST::Node::Ptr &node, const AST::Node::Ptr &parent)
{
    using VGen = Veriparse::Generators::VerilogGenerator;

    if(!node) {
        return 0;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Instancelist: {
        const auto &instancelist = AST::cast_to<AST::Instancelist>(node);
        const auto &instances = instancelist->get_instances();
        if(instances->size() != 1) {
            LOG_ERROR_N(instancelist) << "module not properly resolved";
            return 1;
        }

        const auto &instance = instances->front();
        const std::string &module_name = instance->get_module();
        const std::string &instance_name = instance->get_name();

        auto it_module = m_modules_map.find(module_name);
        if(it_module == m_modules_map.end()) {
            LOG_INFO_N(node) << "keeping " << instance_name << " (" << module_name << ")";
            return 0;
        }
        auto module = it_module->second->clone();

        LOG_INFO_N(node) << "flattenning " << instance_name << " (" << module_name << ")";

        // Manage defparam.
        //
        // Get all defparams that match the instance name. Remove
        // them from the current instance and append them into
        // 'module' (remove buffer the instance name in the defparam
        // name).
        //
        const auto &defparam_module = AST::cast_to<AST::Module>(module);
        auto module_items = defparam_module->get_items();
        if(!module_items) {
            module_items = std::make_shared<AST::Node::List>();
            defparam_module->set_items(module_items);
        }

        auto defparams_range = m_defparams.equal_range(instance_name);
        for(auto it = defparams_range.first; it != defparams_range.second; it++) {
            LOG_INFO_N(node) << "applying defparam " << it->first << " to " << module_name;
            const auto &defp = it->second->get_list()->front();
            defp->get_identifier()->get_hier()->get_labellist()->pop_front();
            module_items->push_back(it->second);
        }

        m_defparams.erase(defparams_range.first, defparams_range.second);

        // Check parameters declared in the instance against
        // declared in the module — value and type parameters both (§23.10).
        auto paramlist_module = Analysis::Module::get_parameter_decl_nodes(module);
        auto paramlist_inst = instance->get_parameterlist();
        if(paramlist_inst) {
            for(auto &param_inst : *paramlist_inst) {
                // if a value is declared, we continue.
                if(param_inst->get_value()) {
                    LOG_INFO_N(node) << instance_name << " (" << module_name << "), "
                                     << "parameter " << param_inst->get_name() << ", "
                                     << "using instanciated value: ("
                                     << VGen().render(param_inst->get_value()) << ")";
                    continue;
                }

                // Check that paremeters exist in the module
                if(!paramlist_module) {
                    LOG_ERROR_N(node) << "no parameter declared in module " << module_name;
                    return 1;
                }

                bool found = false;
                for(auto &param_module : *paramlist_module) {
                    if(param_module->get_name() == param_inst->get_name()) {
                        found = true;
                        const AST::Node::Ptr default_value =
                            Analysis::Module::get_parameter_default(param_module);
                        if(!default_value) {
                            LOG_ERROR_N(param_module) << "no default value declared";
                            return 1;
                        }
                        LOG_INFO_N(node) << instance_name << " (" << module_name << "), "
                                         << "parameter " << param_inst->get_name() << ", "
                                         << "using default value from module definition: "
                                         << VGen().render(default_value) << ")";
                    }
                }

                if(!found) {
                    LOG_ERROR_N(node) << "parameter " << param_inst->get_name()
                                      << " not found in module " << module_name;
                    return 1;
                }
            }
        }

        // Filter null value in paramlist_inst
        if(paramlist_inst) {
            paramlist_inst->remove_if(
                [](const AST::ParamArg::Ptr &p) { return p->get_value() == nullptr; });
        }

        // Resolve the instantiated module. An interface pseudo-module keeps
        // its dead code: its members have no readers inside the interface —
        // the connected modules reference them only after splicing (the
        // final dead-code pass prunes genuinely unused members).
        const bool is_iface = m_iface_design && m_iface_design->is_interface(module_name);
        ModuleFlattener flattener(paramlist_inst, m_modules_map, m_iface_design, m_interfaces_map,
                                  !is_iface, m_fsm_elaboration, m_fsm_report, m_fsm_options);
        if(flattener.run(module)) {
            LOG_ERROR_N(node) << "failed to flatten the module";
            return 1;
        }

        // Construct the (module, instance) tree
        auto current_tree_node = std::make_unique<InstTreeNode>(module_name, instance_name);
        InstTreeNode *const inst_node = current_tree_node.get();
        inst_node->set_dissolved(flattener.m_dissolved, flattener.m_ambiguous_blocks);
        inst_node->set_locals(flattener.m_renamed_locals);

        auto flat_tree_node = flattener.get_instance_tree();
        if(flat_tree_node) {
            auto &children = flat_tree_node->get_children();
            for(auto it = children.begin(); it != children.end(); ++it) {
                current_tree_node->push_child(std::move(*it));
            }
        }

        if(m_instance_tree) {
            m_instance_tree->push_child(std::move(current_tree_node));
        } else {
            LOG_ERROR_N(node) << "No module declaration found in the file";
            return 1;
        }

        // Check if there is some remaining unresolved parameter.
        const auto &remaining_parameters = Analysis::Module::get_parameter_names(module);
        if(!remaining_parameters.empty()) {
            std::string joined = boost::algorithm::join(remaining_parameters, ", ");
            LOG_ERROR_N(node) << "non resolved parameter found for " << instance_name << " ("
                              << module_name << "): " << joined;
            return 1;
        }

        // Prefix content of the module. A prefixed name the enclosing
        // module already uses (`u` + `t` against its own `u_t`) is moved
        // aside. Ports keep their plain prefixed name here: the instance
        // connections are matched on it, and bind() settles their clashes.
        // Each renaming is recorded: a hierarchical name is resolved from
        // it, never from the shape of the flat name.
        const auto &iodir_names = Analysis::Module::get_iodir_names(module);
        const std::set<std::string> port_names(iodir_names.cbegin(), iodir_names.cend());
        InstTreeNode::Renames decl_renames;
        InstTreeNode::Renames scope_renames;
        const auto avoid_declared = [this, &port_names, &node](InstTreeNode::Renames &renames) {
            return [this, &port_names, &node, &renames](const std::string &original,
                                                        const std::string &renamed) {
                std::string actual = renamed;
                if(port_names.count(original) == 0 &&
                   Analysis::UniqueDeclaration::identifier_declaration_exists(renamed,
                                                                              m_declared)) {
                    actual =
                        Analysis::UniqueDeclaration::get_unique_identifier(renamed, m_declared);
                    LOG_DEBUG_N(node)
                        << "'" << renamed << "' is already used, renaming to '" << actual << "'";
                }
                renames[original] = actual;
                return actual;
            };
        };

        inst_node->set_variables(Analysis::Module::get_variable_names(module));

        const std::string prefix = replacement_literal(instance_name) + "_$&";

        AnnotateDeclaration decl_prefixer("^.*$", prefix, false);
        decl_prefixer.set_name_adjuster(avoid_declared(decl_renames));
        if(decl_prefixer.run(module)) {
            LOG_ERROR_N(node) << "cannot prefix module instance";
            return 1;
        }

        AnnotateScope scope_prefixer("^.*$", prefix);
        scope_prefixer.set_name_adjuster(avoid_declared(scope_renames));
        if(scope_prefixer.run(module)) {
            LOG_ERROR_N(node) << "cannot prefix module instance";
            return 1;
        }

        std::set<std::string> block_names;
        for(const auto &renamed : scope_renames) {
            block_names.insert(renamed.second);
        }
        const bool own_name_hidden =
            decl_renames.count(module_name) != 0 || scope_renames.count(module_name) != 0;
        rename_relative_paths(module, decl_renames, block_names,
                              own_name_hidden ? std::string() : module_name);

        inst_node->set_names(decl_renames, scope_renames);
        inst_node->rename_children(decl_renames, scope_renames);

        // Dissolve the child's interface ports before the value-port bind:
        // references through them alias the connected instance's flattened
        // signals; the ports and their connections are dropped.
        const auto &mod_cast = AST::cast_to<AST::Module>(module);
        if(m_iface_design && InterfaceElaboration::bind_interface_ports(
                                 instance, mod_cast, *m_iface_design, m_scope_symbols)) {
            return 1;
        }

        InstTreeNode::Renames port_renames;
        auto binded_items = bind(instance, mod_cast, port_renames);
        inst_node->rename(port_renames, {});
        if(!binded_items) {
            LOG_ERROR_N(node) << "Could not bind " << instance_name << " (" << module_name << ")";
            return 1;
        }

        // Analyze module's declarations
        if(Analysis::UniqueDeclaration::analyze(module, m_declared)) {
            LOG_ERROR_N(module) << "failed to analyze declarations";
            return 1;
        }

        // Append module to binded items and replace the instance
        const auto &mod_items = mod_cast->get_items();
        if(mod_items) {
            binded_items->insert(binded_items->end(), mod_items->begin(), mod_items->end());
        }

        parent->replace(node, binded_items);
    } break;

    case AST::NodeType::Module: {
        const auto &module = AST::cast_to<AST::Module>(node);
        m_instance_tree = std::make_unique<InstTreeNode>(module->get_name(), "");
    }
        // We do not break here to recurse in the module;

    default: {
        int ret = 0;
        AST::Node::ListPtr children = node->get_children();
        for(AST::Node::Ptr &child : *children) {
            ret += flattener(child, node);
        }
        return ret;
    }
    }

    return 0;
}

AST::Node::ListPtr ModuleFlattener::bind(const AST::Instance::Ptr &instance,
                                         const AST::Module::Ptr &module,
                                         std::map<std::string, std::string> &renamed)
{
    const auto &ports = module->get_ports();
    if(!ports) {
        // Nothing to bind
        return std::make_shared<AST::Node::List>();
    }

    // Check consistency
    const auto &inst_ports = instance->get_portlist();
    if(!inst_ports) {
        LOG_ERROR_N(instance) << "module IO and instantiated ports are not consistent";
        return nullptr;
    }

    const auto &decl_items = std::make_shared<AST::Node::List>();
    const auto &assign_items = std::make_shared<AST::Node::List>();

    // Generate
    for(const auto &port_node : *ports) {
        const auto &port = AST::cast_to<AST::Port>(port_node);
        const auto direction = port->get_direction();
        const auto &var = port->get_decl();

        // Don't take ref here because variable can be updated with a
        // new name and we need the original name for the matching.
        const auto var_name = var->get_name();

        // Search for an unique identifier
        LOG_DEBUG_N(var) << "looking for '" << var_name << "' in declared variables";
        const std::string &var_new_name =
            Analysis::UniqueDeclaration::get_unique_identifier(var->get_name(), m_declared);

        // Renamed the cloned declaration
        if(var_new_name != var_name) {
            LOG_DEBUG_N(var) << "renaming '" << var_name << "' to '" << var_new_name << "'";
            // The pattern must match this one name and nothing that merely
            // contains it; both sides are taken literally.
            AnnotateDeclaration renamer("^" + regex_literal(var_name) + "$",
                                        replacement_literal(var_new_name), false);
            // renaming variable in the module will also rename "var"
            renamer.run(module);
            renamed[var_name] = var_new_name;
        }

        // Append declaration
        const auto &decl_var = var->clone();
        decl_items->push_back(decl_var);

        // Generate assignments
        AST::Node::Ptr inst_value = nullptr;
        for(const auto &inst_port : *inst_ports) {
            std::string port_name = instance->get_name() + "_" + inst_port->get_name();
            if(var_name == port_name) {
                inst_value = inst_port->get_value();
                LOG_DEBUG << var_new_name << " matched";
                break;
            }
        }

        if(!inst_value) {
            if(direction == AST::Port::DirectionEnum::INPUT) {
                LOG_WARNING << instance->get_name() << " (" << module->get_name() << ") "
                            << "::" << var_name << ", "
                            << "input left unconnected";
                return nullptr;
            }
            continue;
        }

        AST::Lvalue::Ptr lvalue;
        AST::Rvalue::Ptr rvalue;

        switch(direction) {
        case AST::Port::DirectionEnum::INPUT:
            lvalue = std::make_shared<AST::Lvalue>(
                std::make_shared<AST::Identifier>(nullptr, nullptr, var_new_name));
            rvalue = std::make_shared<AST::Rvalue>(inst_value->clone());

            if(var->is_node_category(AST::NodeType::Net)) {
                assign_items->push_back(
                    std::make_shared<AST::Assign>(lvalue, rvalue, nullptr, nullptr));
            } else {
                const auto &subst =
                    std::make_shared<AST::BlockingSubstitution>(lvalue, rvalue, nullptr, nullptr);
                const auto &senslist = std::make_shared<AST::Sens::List>();
                senslist->push_back(
                    std::make_shared<AST::Sens>(nullptr, nullptr, AST::Sens::TypeEnum::ALL));
                assign_items->push_back(std::make_shared<AST::Always>(
                    std::make_shared<AST::Senslist>(senslist), subst));
            }

            break;

        case AST::Port::DirectionEnum::OUTPUT:
            lvalue = std::make_shared<AST::Lvalue>(inst_value->clone());
            rvalue = std::make_shared<AST::Rvalue>(
                std::make_shared<AST::Identifier>(nullptr, nullptr, var_new_name));
            if(check_output_rvalue_wire(lvalue)) {
                convert_concat_to_lconcat(lvalue->get_var(), lvalue);
                assign_items->push_back(
                    std::make_shared<AST::Assign>(lvalue, rvalue, nullptr, nullptr));
            } else {
                return nullptr;
            }
            break;

        case AST::Port::DirectionEnum::INOUT:
            LOG_ERROR_N(port) << "Inout port not supported during flattening, giving up "
                              << instance->get_name() << " (" << module->get_name() << ") ";
            return nullptr;

        default:
            LOG_FATAL_N(port) << "Unknown IO type";
            return nullptr;
        }
    }

    decl_items->insert(decl_items->end(), assign_items->begin(), assign_items->end());

    return decl_items;
}

bool ModuleFlattener::check_output_rvalue_wire(const AST::Node::Ptr &node)
{
    bool ret = true;

    if(!node) {
        return ret;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Identifier: {
        const auto &id = AST::cast_to<AST::Identifier>(node);
        // A hierarchical output actual addresses an interface member (bus.d):
        // it resolves to a flattened signal after splicing, and a variable
        // member may legally take a single module-output driver (IEEE
        // 1800-2017 §10.3.2), so the wire check is deferred to the consuming
        // tools. A hierarchical target whose base does not name an interface
        // instance is not a drivable local net — reject it loudly rather than
        // emit a dangling reference into the flattened netlist.
        const auto &hier = id->get_hier();
        if(hier) {
            const auto &labels = hier->get_labellist();
            const std::string base =
                (labels && !labels->empty()) ? labels->front()->get_name() : std::string();
            if(!base.empty() && m_scope_symbols.instances.count(base) != 0) {
                break;
            }
            LOG_ERROR_N(node) << "hierarchical output actual '" << base << "." << id->get_name()
                              << "' does not name an interface member";
            ret = false;
            break;
        }
        const auto it = m_var_type_map.find(id->get_name());
        if(it != m_var_type_map.end()) {
            const auto &decl = it->second;
            const auto &var_type = decl->get_type();
            // A wire always accepts the assignment; so does a SystemVerilog
            // logic/bit variable — a variable may be driven by one
            // continuous assignment (IEEE 1800-2017 §10.3.2), and those
            // keywords only parse in SV mode. The variable is a body Var or
            // an ANSI port's ImplicitNet carrying the logic/bit type. A reg
            // stays rejected: the source may be plain Verilog, where
            // assigning a reg is illegal.
            const bool is_sv_variable =
                var_type && (var_type->is_node_type(AST::NodeType::LogicType) ||
                             var_type->is_node_type(AST::NodeType::BitType));
            if(decl->is_node_type(AST::NodeType::WireNet) ||
               ((decl->is_node_type(AST::NodeType::Var) ||
                 decl->is_node_type(AST::NodeType::ImplicitNet)) &&
                is_sv_variable)) {
                ret = true;
            } else {
                LOG_ERROR_N(node) << "Identifier '" << id->get_name()
                                  << "' is not declared as a wire or a logic variable";
                ret = false;
            }
        } else {
            LOG_ERROR_N(node) << "Identifier '" << id->get_name() << "' not declared";
            ret = false;
        }
    } break;

    case AST::NodeType::Indirect:
    case AST::NodeType::Partselect:
    case AST::NodeType::PartselectIndexed:
    case AST::NodeType::PartselectPlusIndexed:
    case AST::NodeType::PartselectMinusIndexed:
    case AST::NodeType::Pointer:
        return check_output_rvalue_wire(AST::cast_to<AST::Indirect>(node)->get_var());

    case AST::NodeType::Repeat:
    case AST::NodeType::StringConst:
    case AST::NodeType::FloatConst:
    case AST::NodeType::IntConst:
    case AST::NodeType::IntConstN:
    case AST::NodeType::UnbasedUnsizedConst:
        LOG_ERROR_N(node) << "Invalid expression in an output port";
        ret = false;
        break;

    default: {
        const auto &children = node->get_children();
        for(AST::Node::Ptr &child : *children) {
            ret &= check_output_rvalue_wire(child);
        }
    }
    }

    return ret;
}

int ModuleFlattener::convert_concat_to_lconcat(const AST::Node::Ptr &node,
                                               const AST::Node::Ptr &parent)
{
    int ret = 0;

    if(!node) {
        return ret;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Concat: {
        const auto &children = node->get_children();
        for(AST::Node::Ptr &child : *children) {
            ret += convert_concat_to_lconcat(child, node);
        }

        const auto &concat = AST::cast_to<AST::Concat>(node);
        const auto &lconcat = std::make_shared<AST::Lconcat>(concat->get_list());

        parent->replace(node, lconcat);
    } break;

    default: {
        const auto &children = node->get_children();
        for(AST::Node::Ptr &child : *children) {
            ret += convert_concat_to_lconcat(child, node);
        }
    }
    }

    return ret;
}

int ModuleFlattener::extract_defparam(const AST::Node::Ptr &node, const AST::Node::Ptr &parent)
{
    int ret = 0;

    if(!node) {
        return ret;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Defparamlist: {
        const auto &defparaml = AST::cast_to<AST::Defparamlist>(node);
        for(const auto &defparam : *defparaml->get_list()) {
            const auto &defp = AST::cast_to<AST::Defparam>(defparam);
            const auto &defplist = std::make_shared<AST::Defparam::List>();
            const auto &new_defparaml = std::make_shared<AST::Defparamlist>();
            new_defparaml->set_list(defplist);
            defplist->push_back(defp);
            const auto &scope =
                defp->get_identifier()->get_hier()->get_labellist()->front()->get_name();
            m_defparams.emplace(scope, new_defparaml);
        }
        parent->remove(node);
    } break;

    default: {
        const auto &children = node->get_children();
        for(AST::Node::Ptr &child : *children) {
            ret += extract_defparam(child, node);
        }
    }
    }

    return ret;
}

int ModuleFlattener::restore_defparam(const AST::Node::Ptr &node)
{
    int ret = 0;

    if(!node) {
        return ret;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Module: {
        const auto &module = AST::cast_to<AST::Module>(node);

        auto items = module->get_items();
        if(!items) {
            items = std::make_shared<AST::Node::List>();
            module->set_items(items);
        }

        for(const auto &entry : m_defparams) {
            items->push_back(entry.second);
        }

        module->set_items(items);
    } break;

    default: {
        const auto &children = node->get_children();
        for(AST::Node::Ptr &child : *children) {
            ret += restore_defparam(child);
        }
    }
    }

    return ret;
}

int ModuleFlattener::replace_scoped_identifiers(const AST::Node::Ptr &node)
{
    int ret = 0;

    if(!node) {
        return ret;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Identifier: {
        const auto &identifier = AST::cast_to<AST::Identifier>(node);

        const auto &scope = identifier->get_hier();
        if(!scope) {
            return 0;
        }

        auto labellist = scope->get_labellist();
        if(!labellist) {
            return 0;
        }

        if(!m_instance_tree) {
            return 0;
        }

        const auto &tree = static_cast<const InstTreeNode &>(*m_instance_tree);
        bool error = false;
        std::size_t consumed = 0;
        // The path may start at the name of the module itself (IEEE
        // 1800-2017 23.8), when nothing in the module has that name.
        std::size_t first = 0;
        const InstTreeNode *inst = tree.match_instances(labellist, first, consumed, error);
        if(!inst && !error && labellist->size() > 1 && !labellist->front()->get_loop() &&
           labellist->front()->get_name() == tree.get_value().first) {
            first = 1;
            inst = tree.match_instances(labellist, first, consumed, error);
        }
        if(inst) {
            const std::string written = Generators::VerilogGenerator().render(identifier);
            const std::string &inst_name = inst->get_value().second;
            const auto &names = inst->get_names();
            const auto &scopes = inst->get_scopes();

            // The labels left after the instance path name scopes of the
            // instance's module, resolved as that module declares them:
            //  - a block that is still there keeps its place in the path;
            //  - a declaration (a kept instance) ends the part of the path
            //    this module renamed: what follows belongs to another
            //    module and is left as written;
            //  - a generate block dissolved when the module was resolved
            //    leaves the path; the name that follows it is looked up in
            //    the names its declarations were given then (ADR-0018).
            // Any other label names nothing the instance declares.
            const auto &dissolved_blocks = inst->get_dissolved();
            const auto kept = std::make_shared<AST::HierLabel::List>();
            std::string dissolved;
            // The labels so far, as written.
            std::string path;
            const auto log_ambiguous = [&](const std::string &name) {
                LOG_ERROR_N(identifier)
                    << "hierarchical reference '" << written << "': instance '" << inst_name
                    << "' has more than one '" << name << "' on that path; it cannot be resolved";
            };
            // A path goes through generate blocks and instances only.
            const auto refuse_procedural = [&]() {
                if(!inst->is_procedural(path)) {
                    return false;
                }
                LOG_ERROR_N(identifier)
                    << "hierarchical reference '" << written << "' goes into a block of a "
                    << "process or into a subroutine of instance '" << inst_name
                    << "', which is not supported: declare what it reads in the module or in "
                    << "a generate block";
                return true;
            };
            bool outside = false;
            auto labelit = std::next(labellist->begin(), first + consumed);
            for(; labelit != labellist->end() && !outside; ++labelit) {
                const AST::HierLabel::Ptr &label = *labelit;
                const std::string source = label->get_name();
                path += source + ".";
                if(inst->is_hidden(path)) {
                    LOG_ERROR_N(identifier)
                        << "hierarchical reference '" << written << "': '" << source
                        << "' is declared in a generate block without a name of instance '"
                        << inst_name << "', and nothing outside that block can name it (IEEE "
                        << "1800-2017 §27.6): give the generate block a name";
                    return 1;
                }
                if(refuse_procedural()) {
                    return 1;
                }
                const std::string given = inst->block_label(path, source);
                if(given.empty()) {
                    log_ambiguous(source);
                    return 1;
                }
                label->set_name(given);
                const auto decl = names.find(given);
                // A block is read at its own path only: one that sits deeper
                // in the instance does not answer to its label alone.
                if(!inst->has_block(path) && decl == names.end()) {
                    LOG_ERROR_N(identifier)
                        << "hierarchical reference '" << written << "': instance '" << inst_name
                        << "' declares no '" << source << "'"
                        << (path == source + "." ? "" : " on that path");
                    return 1;
                }
                const auto block = scopes.find(given);
                if(block != scopes.end()) {
                    label->set_name(block->second);
                    kept->push_back(label);
                    dissolved.clear();
                } else if(decl != names.end()) {
                    // What follows a variable is a member of it, and the
                    // structures of the instance are vectors by now.
                    if(inst->is_variable(source)) {
                        LOG_ERROR_N(identifier)
                            << "hierarchical reference '" << written << "' reads a member of '"
                            << source << "' of instance '" << inst_name
                            << "', which is not supported: read the whole of '" << source
                            << "', or the member in the module that declares it";
                        return 1;
                    }
                    label->set_name(decl->second);
                    kept->push_back(label);
                    outside = true;
                } else if(label->get_loop()) {
                    LOG_ERROR_N(identifier)
                        << "hierarchical reference '" << written << "' goes through '"
                        << label->get_name() << "', a block of a generate loop of instance '"
                        << inst_name << "'; it cannot be resolved";
                    return 1;
                } else if(inst->get_ambiguous().count(label->get_name()) != 0) {
                    LOG_ERROR_N(identifier)
                        << "hierarchical reference '" << written << "': instance '" << inst_name
                        << "' has more than one generate block '" << label->get_name()
                        << "'; it cannot be resolved";
                    return 1;
                } else if(dissolved_blocks.count(label->get_name()) != 0) {
                    dissolved = label->get_name();
                } else {
                    LOG_ERROR_N(identifier)
                        << "hierarchical reference '" << written << "': instance '" << inst_name
                        << "' declares no '" << source << "'";
                    return 1;
                }
            }

            // A local of the last generate block on the path may have been
            // renamed when the module was resolved. What follows a kept
            // instance belongs to another module and is left as written.
            const std::string leaf_written = identifier->get_name();
            if(!outside) {
                const std::string local = inst->local_name(path, leaf_written);
                if(local.empty()) {
                    log_ambiguous(leaf_written);
                    return 1;
                }
                identifier->set_name(local);
            }

            if(outside) {
                kept->insert(kept->end(), labelit, labellist->end());
            } else {
                const std::string leaf = identifier->get_name();
                // The name the declaration has in the instance's module:
                // its own, or the one the dissolved block gave it.
                std::string declared = leaf;
                if(!dissolved.empty()) {
                    const auto &given = dissolved_blocks.at(dissolved);
                    const auto renamed = given.find(leaf);
                    declared = renamed == given.end() ? std::string() : renamed->second;
                }
                const auto decl = names.find(declared);
                if(decl == names.end()) {
                    LOG_ERROR_N(identifier)
                        << "hierarchical reference '" << written << "': instance '" << inst_name
                        << "' declares no '" << leaf_written << "'"
                        << (dissolved.empty() ? "" : " in '" + dissolved + "'");
                    return 1;
                }
                identifier->set_name(decl->second);
            }

            if(kept->empty()) {
                identifier->set_hier(nullptr);
            } else {
                scope->set_labellist(kept);
            }
        } else if(error) {
            LOG_ERROR_N(identifier)
                << "hierarchical reference '" << identifier->get_name()
                << "' indexes a split instance array with a non-constant index; "
                << "the instance cannot be flattened";
            return 1;
        }
    } break;

    default: {
        const auto &children = node->get_children();
        for(AST::Node::Ptr &child : *children) {
            ret += replace_scoped_identifiers(child);
        }
    }
    }

    return ret;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
