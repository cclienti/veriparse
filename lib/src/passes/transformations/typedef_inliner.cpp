// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/typedef_inliner.hpp>
#include <veriparse/passes/transformations/struct_lowering.hpp>

#include <veriparse/AST/node_cast.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/passes/analysis/dimensions.hpp>
#include <veriparse/misc/math.hpp>
#include <veriparse/logger/logger.hpp>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

/// True when the generator emits a declaration's unpacked dims — i.e. when
/// an array typedef merged onto it survives into the output. Deliberately
/// fail-closed (an allow-list): a declaration kind added later must opt in
/// here, and until it does an array typedef in that position errors loudly
/// instead of silently losing its array shape. Mirrors the kinds whose
/// VerilogGenerator renderers pass get_unpacked_dims() to
/// decl_tail_to_string / dims_to_string.
bool renders_unpacked_dims(const AST::Node::Ptr &decl)
{
    return decl->is_node_type(AST::NodeType::Var) || decl->is_node_type(AST::NodeType::Arg) ||
           decl->is_node_type(AST::NodeType::Member) || decl->is_node_type(AST::NodeType::Param) ||
           decl->is_node_type(AST::NodeType::Typedef) || decl->is_node_category(AST::NodeType::Net);
}

/// The concrete type an enum decl type lowers to: its base data type, or the
/// §6.19 default `int` when no base is written. Enum item references are
/// already constants (EnumInliner runs first), so the items are dead weight
/// that would re-declare the enumerators at every flattened splice.
AST::DataType::Ptr lowered_enum(const AST::EnumType::Ptr &etype)
{
    const auto &base = etype->get_base();
    if(base) {
        return AST::cast_to<AST::DataType>(base->clone());
    }
    return std::make_shared<AST::IntType>(etype->get_filename(), etype->get_line());
}

/// The packed width and signedness of an integral alias type: a vector type
/// contributes its dims, an integer atom its fixed width (§6.11). Errors are
/// logged against `at`, prefixed by `what`.
bool integral_width(const AST::DataType::Ptr &type, const AST::Node::Ptr &at,
                    const std::string &what, std::uint64_t &width, bool &is_signed)
{
    width = 1;
    if(!Analysis::Dimensions::integral_base(type, width, is_signed)) {
        LOG_ERROR_N(at) << what << ": only an integral alias is supported";
        return false;
    }
    if(type->get_packed_dims()) {
        Analysis::Dimensions::DimList dims;
        if(!Analysis::Dimensions::extract_arrays(type->get_packed_dims(),
                                                 Analysis::Dimensions::Packing::packed, dims)) {
            LOG_ERROR_N(at) << what << ": the alias width is not constant";
            return false;
        }
        width *= dims.packed_width();
    }
    return true;
}

/// A value declaration: its name shadows an enclosing typedef in expression
/// position. Type-introducing declarations (typedef, type parameter, net
/// type) are not values.
bool is_value_decl(const AST::Node::Ptr &node)
{
    return node->is_node_type(AST::NodeType::Var) || node->is_node_type(AST::NodeType::Param) ||
           node->is_node_type(AST::NodeType::Arg) || node->is_node_category(AST::NodeType::Net);
}

} // namespace

int TypedefInliner::process(AST::Node::Ptr node, AST::Node::Ptr parent)
{
    if(!node) {
        return 0;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Module: {
        const auto &module = AST::cast_to<AST::Module>(node);
        m_real_names = ParamValue::real_names(node);
        m_functions.clear();
        Analysis::Module::get_function_dictionary(node, m_functions);
        m_scopes.emplace_back();
        register_header(module->get_ports(), module->get_params());
        // The body first: it registers the module-scope typedefs, including
        // the package/unit-scope ones PackageInliner splices at its head.
        // Header ports and parameters then resolve against the whole module
        // scope — they lexically precede the body, but the spliced typedefs
        // must stay visible to them.
        int ret = process_items(module->get_items());
        if(ret == 0 && module->get_ports()) {
            for(const AST::Port::Ptr &port : *module->get_ports()) {
                ret |= substitute(port, node);
            }
        }
        if(ret == 0 && module->get_params()) {
            for(const AST::Declaration::Ptr &param : *module->get_params()) {
                ret |= substitute(param, node);
            }
        }
        m_scopes.pop_back();
        return ret;
    }

    case AST::NodeType::Interface: {
        const auto &interface = AST::cast_to<AST::Interface>(node);
        m_real_names = ParamValue::real_names(node);
        m_functions.clear();
        Analysis::Module::get_function_dictionary(node, m_functions);
        m_scopes.emplace_back();
        register_header(interface->get_ports(), interface->get_params());
        int ret = process_items(interface->get_items());
        if(ret == 0 && interface->get_ports()) {
            for(const AST::Port::Ptr &port : *interface->get_ports()) {
                ret |= substitute(port, node);
            }
        }
        if(ret == 0 && interface->get_params()) {
            for(const AST::Declaration::Ptr &param : *interface->get_params()) {
                ret |= substitute(param, node);
            }
        }
        m_scopes.pop_back();
        return ret;
    }

    default: {
        int ret = 0;
        const AST::Node::ListPtr children = node->get_children();
        for(const AST::Node::Ptr &child : *children) {
            ret |= process(child, node);
        }
        return ret;
    }
    }
}

int TypedefInliner::process_items(const AST::Node::ListPtr &items)
{
    if(!items) {
        return 0;
    }

    // Declaration order matters within a body (§6.18): a typedef binds from
    // its item onward, so a body reference to a later typedef fails the
    // lookup below.
    for(auto it = items->begin(); it != items->end();) {
        if((*it)->is_node_type(AST::NodeType::Typedef)) {
            if(register_typedef(AST::cast_to<AST::Typedef>(*it))) {
                return 1;
            }
            it = items->erase(it);
        } else {
            if(substitute(*it, nullptr)) {
                return 1;
            }
            if(is_value_decl(*it)) {
                register_value(AST::cast_to<AST::Declaration>(*it)->get_name());
            } else if((*it)->is_node_type(AST::NodeType::Genvar)) {
                register_value(AST::cast_to<AST::Genvar>(*it)->get_name());
            }
            ++it;
        }
    }
    return 0;
}

void TypedefInliner::register_value(const std::string &name)
{
    // One name cannot denote both a value and a type in one scope (§3.13).
    // The two meet only when the typedef came in through a wildcard import,
    // and there the local declaration is the one the name denotes (§26.3).
    Alias value;
    value.is_value = true;
    m_scopes.back()[name] = value;
}

void TypedefInliner::register_header(const AST::Port::ListPtr &ports,
                                     const AST::Declaration::ListPtr &params)
{
    if(params) {
        for(const AST::Declaration::Ptr &param : *params) {
            if(is_value_decl(param)) {
                register_value(param->get_name());
            }
        }
    }
    if(ports) {
        for(const AST::Port::Ptr &port : *ports) {
            register_value(port->get_name());
        }
    }
}

int TypedefInliner::register_typedef(const AST::Typedef::Ptr &tdef)
{
    Scope &scope = m_scopes.back();
    const std::string &name = tdef->get_name();

    if(!tdef->get_type()) {
        // Forward typedef: bind the name incomplete; the completing
        // definition overwrites it. Referencing it before then is an error
        // (substitute_named_type).
        scope.emplace(name, Alias{});
        return 0;
    }

    // Resolve the aliased type first, so chains collapse eagerly and every
    // binding holds a concrete type. The substitution also merges a chained
    // array typedef's dims onto this typedef.
    if(substitute(tdef->get_type(), tdef)) {
        return 1;
    }

    const auto it = scope.find(name);
    if(it != scope.end() && it->second.is_value) {
        // A wildcard-imported typedef the scope's own declaration of the
        // name hides (§26.3).
        return 0;
    }
    if(it != scope.end() && it->second.complete) {
        LOG_ERROR_N(tdef) << "typedef '" << name << "' is already declared in this scope";
        return 1;
    }

    Alias alias;
    alias.type = tdef->get_type();
    alias.unpacked_dims = tdef->get_unpacked_dims();
    alias.complete = true;
    scope[name] = alias;
    return 0;
}

int TypedefInliner::substitute(const AST::Node::Ptr &node, const AST::Node::Ptr &parent)
{
    if(!node) {
        return 0;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::NamedType:
        return substitute_named_type(AST::cast_to<AST::NamedType>(node), parent);

    case AST::NodeType::TypeCast: {
        // A cast to a typedef of a packed vector type is a width conversion
        // (§6.24.1): it lowers to a SizeCast of the alias's packed width —
        // a TypeCast target has no legal rendering for a non-named type.
        const auto &cast = AST::cast_to<AST::TypeCast>(node);
        if(substitute(cast->get_expr(), node)) {
            return 1;
        }
        const auto &target = cast->get_target();
        if(!target || !target->is_node_type(AST::NodeType::NamedType)) {
            return substitute(target, node);
        }
        return substitute_typedef_cast(cast, parent);
    }

    case AST::NodeType::SystemCall:
        return substitute_type_query(AST::cast_to<AST::SystemCall>(node), parent);

    case AST::NodeType::EnumType: {
        // A declaration's enum type lowers to its base (ADR-0009 §4): the
        // items are dead weight once EnumInliner has inlined every
        // enumerator reference — kept, they would re-declare the enumerators
        // at each flattened splice. The base may itself be an alias
        // (`enum nib_t {..}`), so it substitutes first.
        const auto &etype = AST::cast_to<AST::EnumType>(node);
        if(etype->get_base() && substitute(etype->get_base(), node)) {
            return 1;
        }
        if(parent && parent->is_node_category(AST::NodeType::Declaration) &&
           AST::cast_to<AST::Declaration>(parent)->get_type() == node) {
            AST::cast_to<AST::Declaration>(parent)->set_type(lowered_enum(etype));
        }
        return 0;
    }

    case AST::NodeType::ParamArg: {
        // An instance type actual written as a bare identifier parses as an
        // expression. One name cannot denote both a value and a type in a
        // scope (§3.13), so an identifier that resolves to a typedef alias
        // here — the instantiating scope, where §23.10 evaluates actuals —
        // IS a type actual: rewrite it to the alias's concrete type. Any
        // other identifier is a value actual for the usual passes.
        const auto &parg = AST::cast_to<AST::ParamArg>(node);
        const auto &value = parg->get_value();
        if(value && value->is_node_type(AST::NodeType::Identifier)) {
            const auto &ident = AST::cast_to<AST::Identifier>(value);
            if((!ident->get_scope() || ident->get_scope()->empty()) && !ident->get_hier()) {
                const Alias *alias = lookup(ident->get_name());
                if(alias) {
                    if(!alias->complete) {
                        LOG_ERROR_N(ident)
                            << "forward typedef '" << ident->get_name()
                            << "' is not defined at this reference (IEEE 1800-2017 6.18)";
                        return 1;
                    }
                    if(alias->unpacked_dims && !alias->unpacked_dims->empty()) {
                        // An array-typedef actual: the type and its unpacked
                        // dims travel together as a Typedef value, so the
                        // child's reduction re-attaches the dims (ADR-0010
                        // §7, ADR-0009 §5).
                        const auto &packed = std::make_shared<AST::Typedef>(ident->get_filename(),
                                                                            ident->get_line());
                        packed->set_name(ident->get_name());
                        packed->set_type(AST::cast_to<AST::DataType>(alias->type->clone()));
                        packed->set_unpacked_dims(AST::Dimension::clone_list(alias->unpacked_dims));
                        parg->set_value(packed);
                    } else {
                        parg->set_value(AST::cast_to<AST::DataType>(alias->type->clone()));
                    }
                }
            }
            return 0;
        }
        int ret = 0;
        const AST::Node::ListPtr children = node->get_children();
        for(const AST::Node::Ptr &child : *children) {
            ret |= substitute(child, node);
        }
        return ret;
    }

    // Subroutine bodies are nested scopes too (§6.18): the return type and
    // the ANSI args lexically precede the body, so they resolve against the
    // enclosing scope before the body scope opens.
    case AST::NodeType::Function: {
        const auto &function = AST::cast_to<AST::Function>(node);
        if(function->get_return_type() && substitute(function->get_return_type(), node)) {
            return 1;
        }
        return substitute_subroutine(function->get_args(), function->get_statements(), node);
    }

    case AST::NodeType::Task: {
        const auto &task = AST::cast_to<AST::Task>(node);
        return substitute_subroutine(task->get_args(), task->get_statements(), node);
    }

    // Nested scopes: their typedefs shadow enclosing bindings and are
    // registered/dropped in declaration order.
    case AST::NodeType::Block: {
        m_scopes.emplace_back();
        const int ret = process_items(AST::cast_to<AST::Block>(node)->get_statements());
        m_scopes.pop_back();
        return ret;
    }

    case AST::NodeType::ParallelBlock: {
        m_scopes.emplace_back();
        const int ret = process_items(AST::cast_to<AST::ParallelBlock>(node)->get_statements());
        m_scopes.pop_back();
        return ret;
    }

    case AST::NodeType::ForStatement: {
        // A variable the header declares is local to the loop (§12.7.1).
        const auto &loop = AST::cast_to<AST::ForStatement>(node);
        const auto &pre = loop->get_pre();
        const bool declares = loop->get_var_decl() != AST::ForStatement::Var_declEnum::NONE &&
                              pre && pre->get_left() && pre->get_left()->get_var() &&
                              pre->get_left()->get_var()->is_node_type(AST::NodeType::Identifier);
        m_scopes.emplace_back();
        if(declares) {
            register_value(AST::cast_to<AST::Identifier>(pre->get_left()->get_var())->get_name());
        }
        int ret = 0;
        const AST::Node::ListPtr children = node->get_children();
        for(const AST::Node::Ptr &child : *children) {
            ret |= substitute(child, node);
        }
        m_scopes.pop_back();
        return ret;
    }

    case AST::NodeType::GenerateStatement: {
        m_scopes.emplace_back();
        const int ret = process_items(AST::cast_to<AST::GenerateStatement>(node)->get_items());
        m_scopes.pop_back();
        return ret;
    }

    default: {
        int ret = 0;
        const AST::Node::ListPtr children = node->get_children();
        for(const AST::Node::Ptr &child : *children) {
            ret |= substitute(child, node);
        }
        return ret;
    }
    }
}

int TypedefInliner::substitute_subroutine(const AST::Arg::ListPtr &args,
                                          const AST::Node::ListPtr &statements,
                                          const AST::Node::Ptr &node)
{
    if(args) {
        for(const AST::Arg::Ptr &arg : *args) {
            if(substitute(arg, node)) {
                return 1;
            }
        }
    }
    m_scopes.emplace_back();
    // The args are names of the body scope: they shadow an enclosing
    // typedef of the same name there.
    if(args) {
        for(const AST::Arg::Ptr &arg : *args) {
            register_value(arg->get_name());
        }
    }
    const int ret = process_items(statements);
    m_scopes.pop_back();
    return ret;
}

int TypedefInliner::substitute_named_type(const AST::NamedType::Ptr &named,
                                          const AST::Node::Ptr &parent)
{
    const std::string &name = named->get_name();

    if(named->get_scope()) {
        // Package-scoped references are resolved (and their scope stripped)
        // by PackageInliner before this pass runs.
        LOG_ERROR_N(named) << "unresolved package-scoped type '" << name << "'";
        return 1;
    }

    const Alias *alias = lookup(name);
    if(!alias) {
        LOG_ERROR_N(named) << "'" << name << "' does not name a type";
        return 1;
    }
    if(!alias->complete) {
        LOG_ERROR_N(named) << "forward typedef '" << name
                           << "' is not defined at this reference (IEEE 1800-2017 6.18)";
        return 1;
    }

    const auto &cloned = AST::cast_to<AST::DataType>(alias->type->clone());

    // Packed dims written after the type name (`byte_t [3:0] w`, A.2.2.1
    // `type_identifier { packed_dimension }`) make a packed array of the
    // alias: they vary slowest, so they go in front of the alias's own
    // packed dims (§7.4.1).
    const auto &use_dims = named->get_packed_dims();
    if(use_dims && !use_dims->empty()) {
        if(alias->unpacked_dims && !alias->unpacked_dims->empty()) {
            LOG_ERROR_N(named) << "packed dimensions on array typedef '" << name
                               << "': an unpacked array cannot be packed (IEEE 1800-2017 7.4.1)";
            return 1;
        }
        std::uint64_t base = 1;
        bool is_signed = false;
        const bool is_aggregate = cloned->is_node_type(AST::NodeType::StructType) ||
                                  cloned->is_node_type(AST::NodeType::UnionType);
        if(!is_aggregate) {
            if(!Analysis::Dimensions::integral_base(cloned, base, is_signed) || base != 1) {
                // Integer atoms (and an enum on the default `int` base) are
                // not packed arrays and cannot be packed further.
                LOG_ERROR_N(named) << "packed dimensions on typedef '" << name
                                   << "': only a bit-vector alias, an enum on a bit-vector base or "
                                   << "a packed struct/union can be packed (IEEE 1800-2017 7.4.1)";
                return 1;
            }
            if(is_signed) {
                // The elements are signed but the packed array is not
                // (§7.4.1): an inline vector type cannot carry both.
                LOG_ERROR_N(named) << "packed array of signed typedef '" << name
                                   << "' is not supported: its signed elements have no inline "
                                   << "form (IEEE 1800-2017 7.4.1)";
                return 1;
            }
        }
        const auto &merged = AST::Dimension::clone_list(use_dims);
        if(cloned->get_packed_dims()) {
            merged->insert(merged->end(), cloned->get_packed_dims()->begin(),
                           cloned->get_packed_dims()->end());
        }
        cloned->set_packed_dims(merged);
    }

    // An array typedef (`typedef logic [7:0] mem_t [256]`) makes the alias an
    // array type: its dims move onto the use-site declaration, appended after
    // the declaration's own dims (the declaration's vary slowest, §6.18).
    const bool is_decl_type = parent && parent->is_node_category(AST::NodeType::Declaration) &&
                              AST::cast_to<AST::Declaration>(parent)->get_type() == named;
    if(alias->unpacked_dims && !alias->unpacked_dims->empty()) {
        // An unpacked array type has no anonymous form in SystemVerilog: it
        // is only expressible through a type_identifier (A.2.2.1 —
        // `data_type ::= ... type_identifier { packed_dimension }` admits
        // packed dims only). Substituting the alias away therefore leaves
        // the dims with nowhere legal to go unless the *declaration* has an
        // unpacked-dims slot the generator emits. Positions where the
        // source is legal but the inlined form is not — a nettype data type
        // (§6.6.7(d) explicitly allows a fixed-size unpacked array), a
        // subroutine return type (A.2.6), a cast target, a packed context —
        // are rejected loudly rather than silently losing the array shape.
        // This is the ADR-0009 §8 family of knowingly narrowed semantics.
        if(!is_decl_type || !renders_unpacked_dims(parent)) {
            LOG_ERROR_N(named) << "array typedef '" << name
                               << "' cannot be inlined here: an unpacked array type is only "
                               << "expressible through a type name";
            return 1;
        }
        const auto &decl = AST::cast_to<AST::Declaration>(parent);
        auto dims = decl->get_unpacked_dims();
        if(!dims) {
            dims = std::make_shared<AST::Dimension::List>();
        }
        const auto &extra = AST::Dimension::clone_list(alias->unpacked_dims);
        dims->insert(dims->end(), extra->begin(), extra->end());
        decl->set_unpacked_dims(dims);
    }

    if(is_decl_type) {
        AST::cast_to<AST::Declaration>(parent)->set_type(cloned);
    } else if(parent) {
        parent->replace(named, cloned);
    } else {
        LOG_ERROR_N(named) << "type reference '" << name << "' has no enclosing node";
        return 1;
    }
    return 0;
}

int TypedefInliner::substitute_typedef_cast(const AST::TypeCast::Ptr &cast,
                                            const AST::Node::Ptr &parent)
{
    const auto &named = AST::cast_to<AST::NamedType>(cast->get_target());
    const std::string &name = named->get_name();

    if(named->get_scope()) {
        // Package-scoped references are resolved (and their scope stripped)
        // by PackageInliner before this pass runs. Looking up the bare name
        // could silently bind a same-named local typedef instead.
        LOG_ERROR_N(named) << "unresolved package-scoped type '" << name << "'";
        return 1;
    }

    const Alias *alias = lookup(name);
    if(!alias) {
        LOG_ERROR_N(named) << "'" << name << "' does not name a type";
        return 1;
    }
    if(!alias->complete) {
        LOG_ERROR_N(named) << "forward typedef '" << name
                           << "' is not defined at this reference (IEEE 1800-2017 6.18)";
        return 1;
    }
    if(alias->unpacked_dims && !alias->unpacked_dims->empty()) {
        // A cast target is a type position with no unpacked-dims slot, and
        // the lowering below is a width conversion — an array alias has no
        // width. Same representability limit as the declaration path.
        LOG_ERROR_N(named) << "cast to array typedef '" << name
                           << "': an unpacked array type has no width to cast to";
        return 1;
    }

    // An integral alias lowers to a size cast of its packed width (§6.24.1):
    // a vector type contributes its dims, an integer atom its fixed width
    // (§6.11). A size cast keeps the operand's signedness, so a signed alias
    // additionally wraps in a signing cast. Reject non-integral aliases
    // loudly rather than mis-render.
    bool is_signed = false;
    std::uint64_t width = 1;
    if(!integral_width(alias->type, named, "cast to typedef '" + name + "'", width, is_signed)) {
        return 1;
    }

    const AST::Node::Ptr operand = ParamValue::integral_operand(
        cast->get_expr(), m_real_names, m_functions, "cast to typedef '" + name + "'");
    if(!operand) {
        return 1;
    }
    const auto &size = std::make_shared<AST::IntConstN>(10, -1, true, Misc::Math::u64_to_mpz(width),
                                                        cast->get_filename(), cast->get_line());
    AST::Node::Ptr lowered =
        std::make_shared<AST::SizeCast>(size, operand, cast->get_filename(), cast->get_line());
    if(is_signed) {
        lowered = std::make_shared<AST::SigningCast>(lowered, AST::SigningCast::SigningEnum::SIGNED,
                                                     cast->get_filename(), cast->get_line());
    }
    if(!parent) {
        LOG_ERROR_N(cast) << "cast to typedef '" << name << "' has no enclosing node";
        return 1;
    }
    parent->replace(cast, lowered);
    return 0;
}

int TypedefInliner::substitute_type_query(const AST::SystemCall::Ptr &call,
                                          const AST::Node::Ptr &parent)
{
    // A bare identifier argument that resolves to a typedef here IS a type
    // argument: one name cannot denote both a value and a type in a scope
    // (§3.13), and value declarations shadow the typedef (register_value).
    const auto &args = call->get_args();
    AST::Identifier::Ptr type_arg;
    const Alias *alias = nullptr;
    if(args) {
        for(const AST::Node::Ptr &arg : *args) {
            if(!arg || !arg->is_node_type(AST::NodeType::Identifier)) {
                continue;
            }
            const auto &ident = AST::cast_to<AST::Identifier>(arg);
            if((ident->get_scope() && !ident->get_scope()->empty()) || ident->get_hier()) {
                continue;
            }
            alias = lookup_in_expression(ident->get_name());
            if(alias) {
                type_arg = ident;
                break;
            }
        }
    }

    if(!alias) {
        int ret = 0;
        const AST::Node::ListPtr children = call->get_children();
        for(const AST::Node::Ptr &child : *children) {
            ret |= substitute(child, call);
        }
        return ret;
    }

    // Only `$bits` is evaluated over a type: the typedef is dropped by this
    // pass, so any other type query would be left naming nothing.
    const std::string &name = type_arg->get_name();
    if(call->get_syscall() != "bits") {
        LOG_ERROR_N(call) << "$" << call->get_syscall() << " of typedef '" << name
                          << "' is not supported: only $bits of a type is evaluated "
                          << "(IEEE 1800-2017 20.6.2)";
        return 1;
    }
    if(args->size() != 1) {
        LOG_ERROR_N(call) << "$bits takes a single argument (IEEE 1800-2017 20.6.2)";
        return 1;
    }
    if(!alias->complete) {
        LOG_ERROR_N(type_arg) << "forward typedef '" << name
                              << "' is not defined at this reference (IEEE 1800-2017 6.18)";
        return 1;
    }

    // $bits of a type is the bit count of a variable of that type (§20.6.2):
    // the packed width of an integral or packed aggregate alias, times the
    // element count of an array typedef's unpacked dims.
    const std::string what = "$bits of typedef '" + name + "'";
    const auto &type = alias->type;
    std::uint64_t width = 1;
    if(type->is_node_type(AST::NodeType::StructType) ||
       type->is_node_type(AST::NodeType::UnionType)) {
        if(StructLowering::aggregate_width(type, name, width)) {
            return 1;
        }
    } else {
        bool is_signed = false;
        if(!integral_width(type, type_arg, what, width, is_signed)) {
            return 1;
        }
    }
    if(alias->unpacked_dims && !alias->unpacked_dims->empty()) {
        Analysis::Dimensions::DimList dims;
        if(!Analysis::Dimensions::extract_arrays(alias->unpacked_dims,
                                                 Analysis::Dimensions::Packing::unpacked, dims)) {
            LOG_ERROR_N(type_arg) << what << ": the array size is not constant";
            return 1;
        }
        for(const auto &dim : dims.list) {
            width *= dim.width;
        }
    }

    if(!parent) {
        LOG_ERROR_N(call) << what << " has no enclosing node";
        return 1;
    }
    // The return type is integer (§20.6.2): an unsized signed decimal.
    parent->replace(call,
                    std::make_shared<AST::IntConstN>(10, -1, true, Misc::Math::u64_to_mpz(width),
                                                     call->get_filename(), call->get_line()));
    return 0;
}

const TypedefInliner::Alias *TypedefInliner::lookup(const std::string &name) const
{
    for(auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it) {
        const auto found = it->find(name);
        if(found != it->end() && !found->second.is_value) {
            return &found->second;
        }
    }
    return nullptr;
}

const TypedefInliner::Alias *TypedefInliner::lookup_in_expression(const std::string &name) const
{
    for(auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it) {
        const auto found = it->find(name);
        if(found != it->end()) {
            return found->second.is_value ? nullptr : &found->second;
        }
    }
    return nullptr;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
