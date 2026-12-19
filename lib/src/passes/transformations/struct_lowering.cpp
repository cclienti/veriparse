// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/struct_lowering.hpp>

#include <veriparse/AST/node_cast.hpp>
#include <veriparse/passes/transformations/param_value.hpp>
#include <veriparse/passes/analysis/dimensions.hpp>
#include <veriparse/misc/math.hpp>
#include <veriparse/logger/logger.hpp>
#include <functional>

#include <algorithm>
#include <vector>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

namespace
{

/// A constant unsized decimal literal.
AST::Node::Ptr make_const(std::uint64_t value, const AST::Node::Ptr &at)
{
    return std::make_shared<AST::IntConstN>(10, -1, true, Misc::Math::u64_to_mpz(value),
                                            at->get_filename(), at->get_line());
}

bool is_aggregate(const AST::DataType::Ptr &type)
{
    return type && (type->is_node_type(AST::NodeType::StructType) ||
                    type->is_node_type(AST::NodeType::UnionType));
}

} // namespace

int StructLowering::aggregate_width(const AST::DataType::Ptr &type, const std::string &name,
                                    std::uint64_t &width)
{
    if(!is_aggregate(type)) {
        LOG_ERROR_N(type) << "'" << name << "' is not a struct or union type";
        return 1;
    }
    // The layout computation reads no pass state: a scratch instance serves.
    std::map<std::string, MemberInfo> members;
    if(StructLowering().compute_layout(type, name, width, members)) {
        return 1;
    }
    if(type->get_packed_dims() && !type->get_packed_dims()->empty()) {
        Analysis::Dimensions::DimList dims;
        if(!Analysis::Dimensions::extract_arrays(type->get_packed_dims(),
                                                 Analysis::Dimensions::Packing::packed, dims)) {
            LOG_ERROR_N(type) << "'" << name << "': the packed array width is not constant";
            return 1;
        }
        width *= dims.packed_width();
    }
    return 0;
}

int StructLowering::process(AST::Node::Ptr node, AST::Node::Ptr parent)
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
        return process_definition(module->get_ports(), module->get_items(), node);
    }

    case AST::NodeType::Interface: {
        const auto &interface = AST::cast_to<AST::Interface>(node);
        m_real_names = ParamValue::real_names(node);
        m_functions.clear();
        Analysis::Module::get_function_dictionary(node, m_functions);
        return process_definition(interface->get_ports(), interface->get_items(), node);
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

int StructLowering::process_definition(const AST::Port::ListPtr &ports,
                                       const AST::Node::ListPtr &items, const AST::Node::Ptr &node)
{
    m_scopes.emplace_back();
    int ret = 0;
    // Ports first: their decls are module-scope names, visible to the
    // whole body (like the header refinement of ADR-0009 §2).
    if(ports) {
        for(const AST::Port::Ptr &port : *ports) {
            if(port->get_decl()) {
                ret |= register_decl(port->get_decl());
            }
        }
    }
    if(ret == 0) {
        ret = process_items(items, node);
    }
    m_scopes.pop_back();
    return ret;
}

int StructLowering::scoped_items(const AST::Node::ListPtr &items, const AST::Node::Ptr &node)
{
    m_scopes.emplace_back();
    const int ret = process_items(items, node);
    m_scopes.pop_back();
    return ret;
}

int StructLowering::process_items(const AST::Node::ListPtr &items, const AST::Node::Ptr &node)
{
    if(!items) {
        return 0;
    }
    // Scope-level declarations bind scope-wide (module/generate/block
    // names resolve at elaboration), so registration precedes rewriting.
    // An attribute instance opens no scope (§5.12): a declaration it
    // decorates registers here too.
    const std::function<int(const AST::Node::Ptr &)> register_item =
        [&](const AST::Node::Ptr &item) -> int {
        if(!item) {
            return 0;
        }
        if(item->is_node_category(AST::NodeType::Declaration)) {
            return register_decl(AST::cast_to<AST::Declaration>(item));
        }
        if(item->is_node_type(AST::NodeType::Pragmalist)) {
            const auto &wrapped = AST::cast_to<AST::Pragmalist>(item)->get_statements();
            if(wrapped) {
                for(const AST::Node::Ptr &inner : *wrapped) {
                    if(register_item(inner)) {
                        return 1;
                    }
                }
            }
        }
        return 0;
    };
    for(const AST::Node::Ptr &item : *items) {
        if(register_item(item)) {
            return 1;
        }
    }
    for(const AST::Node::Ptr &item : *items) {
        if(rewrite(item, node, false)) {
            return 1;
        }
    }
    return 0;
}

int StructLowering::register_decl(const AST::Declaration::Ptr &decl)
{
    if(!is_aggregate(decl->get_type())) {
        return 0;
    }
    const auto &vec = lower_type(decl->get_type(), decl->get_name());
    if(!vec) {
        return 1;
    }
    // An assignment pattern over an arrayed declaration gives one value per
    // element, not per member; record it so the lowering can tell them apart.
    const auto &dims = decl->get_unpacked_dims();
    m_scopes.back()[decl->get_name()].is_array = dims && !dims->empty();
    decl->set_type(vec);
    return 0;
}

AST::DataType::Ptr StructLowering::lower_type(const AST::DataType::Ptr &type,
                                              const std::string &name)
{
    // A packed array of aggregates (`struct packed {..} [1:0] v`) would
    // need per-element member maps; reject rather than lower at the wrong
    // width.
    if(type->get_packed_dims() && !type->get_packed_dims()->empty()) {
        LOG_ERROR_N(type) << "'" << name << "': a packed array of aggregates is not supported";
        return nullptr;
    }

    Layout layout;
    layout.is_signed = type->get_signing() == AST::DataType::SigningEnum::SIGNED;
    layout.is_union = type->is_node_type(AST::NodeType::UnionType);
    if(compute_layout(type, name, layout.width, layout.members)) {
        return nullptr;
    }

    // The declaration becomes its equivalent vector (§7.2.1/§7.3.1): a
    // logic [W-1:0], signed when the aggregate is declared signed.
    const auto &vec = std::make_shared<AST::LogicType>(type->get_filename(), type->get_line());
    if(layout.is_signed) {
        vec->set_signing(AST::DataType::SigningEnum::SIGNED);
    }
    const auto &range = std::make_shared<AST::RangeDim>(type->get_filename(), type->get_line());
    range->set_left(make_const(layout.width - 1, type));
    range->set_right(make_const(0, type));
    const auto &dims = std::make_shared<AST::Dimension::List>();
    dims->push_back(range);
    vec->set_packed_dims(dims);

    m_scopes.back()[name] = layout;
    return vec;
}

int StructLowering::compute_layout(const AST::DataType::Ptr &type, const std::string &decl_name,
                                   std::uint64_t &width, std::map<std::string, MemberInfo> &members)
{
    const bool is_union = type->is_node_type(AST::NodeType::UnionType);
    const bool is_packed = is_union ? AST::cast_to<AST::UnionType>(type)->get_is_packed()
                                    : AST::cast_to<AST::StructType>(type)->get_is_packed();
    if(is_union && AST::cast_to<AST::UnionType>(type)->get_is_tagged()) {
        // §7.3.2 gives a PACKED tagged union a standard bit layout (tag bits
        // plus the widest member, tag towards the MSBs), so it is lowerable by
        // the same vector mapping — merely unimplemented, like the unpacked
        // forms below. Unreachable today: `tagged` is not a scanner keyword,
        // so such a union never parses.
        LOG_ERROR_N(type) << "'" << decl_name
                          << "': a tagged union is not supported yet (IEEE 1800-2017 7.3.2)";
        return 1;
    }
    if(!is_packed) {
        // Not a language restriction in either case: the construct is legal
        // and synthesizable, it is this vector lowering that needs a defined
        // bit layout (§7.2.1) an unpacked aggregate does not have. What could
        // replace it differs, hence two messages: an unpacked STRUCT could be
        // split into one signal per member (ADR-0011 §5), while an unpacked
        // UNION is a single storage location read back through any member
        // type (§7.3) — splitting it would change behaviour, so no such
        // lowering is promised for it.
        if(is_union) {
            LOG_ERROR_N(type) << "'" << decl_name
                              << "': an unpacked union is not supported yet: it has no defined "
                                 "bit layout to lower to a vector, and its members share one "
                                 "storage location (IEEE 1800-2017 7.3), so they cannot be "
                                 "lowered to separate signals either";
        } else {
            LOG_ERROR_N(type) << "'" << decl_name
                              << "': an unpacked struct is not supported yet: it has no defined "
                                 "bit layout to lower to a vector (IEEE 1800-2017 7.2), and "
                                 "lowering it member by member is not implemented";
        }
        return 1;
    }

    const AST::Member::ListPtr member_list =
        is_union ? AST::cast_to<AST::UnionType>(type)->get_members()
                 : AST::cast_to<AST::StructType>(type)->get_members();
    if(!member_list || member_list->empty()) {
        LOG_ERROR_N(type) << "'" << decl_name << "': a packed struct/union needs members";
        return 1;
    }

    // Gather each member's width, then assign slices: a struct stacks them
    // first-member-at-MSBs (§7.2.1); a union overlays them all on [W-1:0],
    // every member the same width (§7.3.1).
    std::vector<std::pair<AST::Member::Ptr, MemberInfo>> infos;
    std::uint64_t total = 0;
    for(const AST::Member::Ptr &member : *member_list) {
        MemberInfo info;
        std::uint64_t w = 0;
        if(member_width(member, w, info)) {
            return 1;
        }
        info.msb = w; // width, repositioned below
        if(is_union) {
            if(total != 0 && w != total) {
                LOG_ERROR_N(member) << "packed union '" << decl_name
                                    << "': members have differing widths (IEEE 1800-2017 7.3.1)";
                return 1;
            }
            total = w;
        } else {
            total += w;
        }
        infos.emplace_back(member, info);
    }

    std::uint64_t remaining = total;
    for(auto &entry : infos) {
        const std::uint64_t w = entry.second.msb;
        if(is_union) {
            entry.second.msb = total - 1;
            entry.second.lsb = 0;
        } else {
            entry.second.msb = remaining - 1;
            entry.second.lsb = remaining - w;
            remaining -= w;
        }
        // Nested members were computed relative to their own aggregate;
        // shift them to absolute positions within the outer vector.
        std::vector<MemberInfo *> stack;
        for(auto &sub : entry.second.members) {
            stack.push_back(&sub.second);
        }
        while(!stack.empty()) {
            MemberInfo *info = stack.back();
            stack.pop_back();
            info->msb += entry.second.lsb;
            info->lsb += entry.second.lsb;
            for(auto &sub : info->members) {
                stack.push_back(&sub.second);
            }
        }
        members[entry.first->get_name()] = entry.second;
    }

    width = total;
    return 0;
}

int StructLowering::member_width(const AST::Member::Ptr &member, std::uint64_t &width,
                                 MemberInfo &info)
{
    if(member->get_unpacked_dims() && !member->get_unpacked_dims()->empty()) {
        LOG_ERROR_N(member) << "member '" << member->get_name()
                            << "': unpacked dims are not legal in a packed aggregate";
        return 1;
    }

    const auto &type = member->get_type();
    if(!type) {
        LOG_ERROR_N(member) << "member '" << member->get_name() << "' has no type";
        return 1;
    }

    // A nested packed aggregate recurses; its slice bounds are made
    // absolute by the caller. Selects address its sub-members, never the
    // aggregate as an array.
    if(is_aggregate(type)) {
        if(type->get_packed_dims() && !type->get_packed_dims()->empty()) {
            LOG_ERROR_N(member) << "member '" << member->get_name()
                                << "': a packed array of aggregates is not supported";
            return 1;
        }
        info.is_signed = type->get_signing() == AST::DataType::SigningEnum::SIGNED;
        info.sel = SelKind::none;
        info.is_union = type->is_node_type(AST::NodeType::UnionType);
        return compute_layout(type, member->get_name(), width, info.members);
    }

    std::uint64_t base = 1;
    if(!Analysis::Dimensions::integral_base(type, base, info.is_signed)) {
        LOG_ERROR_N(member) << "member '" << member->get_name()
                            << "': not an integral type (IEEE 1800-2017 7.2.1)";
        return 1;
    }

    // Selects into the member fold against its DECLARED range (§7.4.2):
    // record it for single-range vector shapes; an atom addresses as
    // [W-1:0]. A multi-dim member cannot fold a select (an element select
    // is not a bit select) — accessing it whole stays fine.
    const auto &pdims = type->get_packed_dims();
    const std::size_t ndims = pdims ? pdims->size() : 0;
    if(ndims == 0) {
        width = base;
        info.sel = SelKind::descending;
        info.range_left = static_cast<std::int64_t>(base) - 1;
        info.range_right = 0;
        return 0;
    }

    Analysis::Dimensions::DimList dims;
    if(!Analysis::Dimensions::extract_arrays(pdims, Analysis::Dimensions::Packing::packed, dims)) {
        LOG_ERROR_N(member) << "struct member '" << member->get_name()
                            << "': the width is not constant";
        return 1;
    }
    width = base * dims.packed_width();

    if(ndims == 1 && base == 1) {
        Analysis::Dimensions::DimInfo dim;
        if(!Analysis::Dimensions::extract_dimension(pdims->front(),
                                                    Analysis::Dimensions::Packing::packed, dim)) {
            LOG_ERROR_N(member) << "struct member '" << member->get_name()
                                << "': the width is not constant";
            return 1;
        }
        // DimInfo keeps the written bounds: msb = left, lsb = right, and
        // is_big = left > right — i.e. a conventional descending range.
        info.sel = dim.is_big ? SelKind::descending : SelKind::ascending;
        info.range_left = dim.msb;
        info.range_right = dim.lsb;
    } else {
        info.sel = SelKind::none;
    }
    return 0;
}

std::vector<std::pair<std::string, const StructLowering::MemberInfo *>>
StructLowering::ordered_members(const std::map<std::string, MemberInfo> &members)
{
    std::vector<std::pair<std::string, const MemberInfo *>> ordered;
    ordered.reserve(members.size());
    for(const auto &entry : members) {
        ordered.emplace_back(entry.first, &entry.second);
    }
    std::sort(ordered.begin(), ordered.end(),
              [](const auto &a, const auto &b) { return a.second->msb > b.second->msb; });
    return ordered;
}

AST::Node::Ptr StructLowering::apply_default(const AST::Node::Ptr &value, const MemberInfo &info,
                                             const std::string &path)
{
    // §10.9.2: "For unmatched structure members, the type and default
    // specifiers are applied recursively ... to each member of the
    // substructure" — a nested aggregate takes the default in every one of
    // its own members, not once over its total width.
    if(info.members.empty()) {
        const AST::Node::Ptr operand =
            ParamValue::integral_operand(value, m_real_names, m_functions, "'" + path + "'");
        if(!operand) {
            return nullptr;
        }
        const auto &sized =
            std::make_shared<AST::SizeCast>(value->get_filename(), value->get_line());
        sized->set_size(make_const(info.msb - info.lsb + 1, value));
        sized->set_expr(operand->clone());
        return AST::to_node(sized);
    }

    if(info.is_union) {
        LOG_ERROR_N(value) << "'" << path
                           << "': a packed union member cannot take a pattern default: its "
                              "members overlay one another (IEEE 1800-2017 7.3.1)";
        return nullptr;
    }

    const auto &values = std::make_shared<AST::Node::List>();
    for(const auto &entry : ordered_members(info.members)) {
        const AST::Node::Ptr sub = apply_default(value, *entry.second, path + "." + entry.first);
        if(!sub) {
            return nullptr;
        }
        values->push_back(sub);
    }
    const auto &concat = std::make_shared<AST::Concat>(value->get_filename(), value->get_line());
    concat->set_list(values);
    return AST::to_node(concat);
}

AST::Node::Ptr StructLowering::lower_member_value(const AST::Node::Ptr &value,
                                                  const MemberInfo &info, const std::string &path)
{
    if(value->is_node_type(AST::NodeType::AssignmentPattern)) {
        // A nested pattern lowers against the member's own layout; left
        // as-is it would face a vector operand and mean something else.
        if(info.members.empty()) {
            LOG_ERROR_N(value) << "'" << path
                               << "': an assignment pattern cannot initialize a non-aggregate "
                                  "member";
            return nullptr;
        }
        return lower_pattern_over(AST::cast_to<AST::AssignmentPattern>(value), info.members, path);
    }

    // §10.9: a pattern entry assigns — extended or truncated to the member —
    // whereas a concat element keeps its own width.
    const AST::Node::Ptr operand =
        ParamValue::integral_operand(value, m_real_names, m_functions, "'" + path + "'");
    if(!operand) {
        return nullptr;
    }
    const auto &sized = std::make_shared<AST::SizeCast>(value->get_filename(), value->get_line());
    sized->set_size(make_const(info.msb - info.lsb + 1, value));
    sized->set_expr(operand->clone());
    return AST::to_node(sized);
}

AST::Node::Ptr StructLowering::lower_pattern_over(const AST::AssignmentPattern::Ptr &pattern,
                                                  const std::map<std::string, MemberInfo> &members,
                                                  const std::string &path)
{
    if(pattern->get_times()) {
        LOG_ERROR_N(pattern) << "'" << path
                             << "': a replicated assignment pattern is not supported yet";
        return nullptr;
    }

    const AST::Node::ListPtr items = pattern->get_items();
    if(!items || items->empty()) {
        LOG_ERROR_N(pattern) << "'" << path << "': an empty assignment pattern";
        return nullptr;
    }

    const auto ordered = ordered_members(members);

    // Syntax 10-5 makes a pattern either all-positional or all-keyed; mixing
    // them would leave the meaning to whichever entry is applied last.
    std::map<std::string, AST::Node::Ptr> by_member;
    AST::Node::Ptr default_value;
    std::size_t positional = 0;
    bool saw_keyed = false;
    bool saw_positional = false;

    for(const AST::Node::Ptr &item : *items) {
        if(item->is_node_type(AST::NodeType::PatternItem)) {
            const auto &entry = AST::cast_to<AST::PatternItem>(item);
            if(entry->get_is_default()) {
                default_value = entry->get_value();
                continue;
            }
            saw_keyed = true;
            const auto &key = entry->get_key();
            if(!key || !key->is_node_type(AST::NodeType::Identifier)) {
                LOG_ERROR_N(item) << "'" << path
                                  << "': only member-name keys are supported in an assignment "
                                     "pattern over a struct";
                return nullptr;
            }
            const auto &key_id = AST::cast_to<AST::Identifier>(key);
            const auto &key_hier = key_id->get_hier();
            if(key_hier && key_hier->get_labellist() && !key_hier->get_labellist()->empty()) {
                // §10.9.2: "The named member shall be at the top level of the
                // structure; a member with the same name in some level of
                // substructure shall not be set."
                LOG_ERROR_N(item) << "'" << path
                                  << "': a pattern key names a member at the top level of the "
                                     "structure, not a nested one (IEEE 1800-2017 10.9.2)";
                return nullptr;
            }
            const std::string member = key_id->get_name();
            auto found = members.find(member);
            if(found == members.end()) {
                LOG_ERROR_N(item) << "'" << path << "' has no member '" << member << "'";
                return nullptr;
            }
            by_member[member] = entry->get_value();
            continue;
        }

        saw_positional = true;
        if(positional >= ordered.size()) {
            LOG_ERROR_N(item) << "'" << path
                              << "': the assignment pattern has more entries than members";
            return nullptr;
        }
        by_member[ordered[positional].first] = item;
        ++positional;
    }

    if(saw_keyed && saw_positional) {
        LOG_ERROR_N(pattern) << "'" << path
                             << "': an assignment pattern is either positional and keyed, not "
                                "both (IEEE 1800-2017 Syntax 10-5)";
        return nullptr;
    }

    const auto &values = std::make_shared<AST::Node::List>();
    for(const auto &entry : ordered) {
        auto it = by_member.find(entry.first);
        AST::Node::Ptr lowered;
        if(it != by_member.end()) {
            lowered = lower_member_value(it->second, *entry.second, path + "." + entry.first);
        } else if(default_value) {
            lowered = apply_default(default_value, *entry.second, path + "." + entry.first);
        } else {
            LOG_ERROR_N(pattern) << "'" << path << "': the assignment pattern gives no value for "
                                 << "member '" << entry.first << "'";
            return nullptr;
        }
        if(!lowered) {
            return nullptr;
        }
        values->push_back(lowered);
    }

    const auto &concat =
        std::make_shared<AST::Concat>(pattern->get_filename(), pattern->get_line());
    concat->set_list(values);
    return AST::to_node(concat);
}

const std::map<std::string, StructLowering::MemberInfo> *
StructLowering::pattern_target(const AST::Identifier::Ptr &target, std::string &path,
                               bool &rejected)
{
    rejected = false;
    // A hierarchical identifier keeps the ROOT in its first hier label and
    // its own name as the last path element (`memtgt.i` is name "i", labels
    // ["memtgt"]) — the same shape rewrite_access resolves.
    const auto &hier = target->get_hier();
    const auto &labels = hier ? hier->get_labellist() : nullptr;
    const bool hierarchical = labels && !labels->empty();
    const std::string root = hierarchical ? labels->front()->get_name() : target->get_name();

    const Layout *layout = lookup(root);
    if(!layout) {
        return nullptr;
    }
    path = root;

    if(layout->is_array) {
        // One value per element, not per member — a different lowering.
        LOG_ERROR_N(target) << "'" << path
                            << "': an assignment pattern over an array of aggregates is not "
                               "supported yet";
        rejected = true;
        return nullptr;
    }
    if(layout->is_union) {
        LOG_ERROR_N(target) << "'" << path
                            << "': an assignment pattern over a packed union is not supported: "
                               "its members overlay one another (IEEE 1800-2017 7.3.1), so there "
                               "is no concatenation to lower to";
        rejected = true;
        return nullptr;
    }

    // A hierarchical target names a member; walk to its own layout.
    if(!hierarchical) {
        return &layout->members;
    }

    const std::map<std::string, MemberInfo> *level = &layout->members;
    const MemberInfo *info = nullptr;
    for(auto it = std::next(labels->begin());; ++it) {
        const std::string name = (it == labels->end()) ? target->get_name() : (*it)->get_name();
        auto found = level->find(name);
        if(found == level->end()) {
            LOG_ERROR_N(target) << "'" << path << "' has no member '" << name << "'";
            rejected = true;
            return nullptr;
        }
        info = &found->second;
        path += "." + name;
        level = &info->members;
        if(it == labels->end()) {
            break;
        }
    }

    if(info->members.empty()) {
        LOG_ERROR_N(target) << "'" << path
                            << "': an assignment pattern cannot initialize a non-aggregate member";
        rejected = true;
        return nullptr;
    }
    if(info->is_union) {
        LOG_ERROR_N(target) << "'" << path
                            << "': an assignment pattern over a packed union is not supported "
                               "(IEEE 1800-2017 7.3.1)";
        rejected = true;
        return nullptr;
    }
    return &info->members;
}

int StructLowering::lower_declaration_pattern(const AST::Var::Ptr &var)
{
    const auto &init = var->get_init();
    if(!init || !init->get_var() ||
       !init->get_var()->is_node_type(AST::NodeType::AssignmentPattern)) {
        return 0;
    }
    const Layout *layout = lookup(var->get_name());
    if(!layout) {
        return 0;
    }
    if(layout->is_array || layout->is_union) {
        LOG_ERROR_N(var) << "'" << var->get_name()
                         << "': an assignment pattern over an array of aggregates or a packed "
                            "union is not supported yet";
        return 1;
    }

    const AST::Node::Ptr lowered = lower_pattern_over(
        AST::cast_to<AST::AssignmentPattern>(init->get_var()), layout->members, var->get_name());
    if(!lowered) {
        return 1;
    }
    init->set_var(lowered);
    return 0;
}

int StructLowering::lower_assignment_pattern(const AST::Node::Ptr &assign)
{
    const auto &left = AST::cast_to<AST::Assign>(assign)->get_left();
    const auto &right = AST::cast_to<AST::Assign>(assign)->get_right();
    if(!left || !right || !left->get_var() || !right->get_var()) {
        return 0;
    }
    if(!left->get_var()->is_node_type(AST::NodeType::Identifier) ||
       !right->get_var()->is_node_type(AST::NodeType::AssignmentPattern)) {
        return 0;
    }

    std::string path;
    bool rejected = false;
    const auto *members =
        pattern_target(AST::cast_to<AST::Identifier>(left->get_var()), path, rejected);
    if(!members) {
        return rejected ? 1 : 0;
    }

    const AST::Node::Ptr lowered =
        lower_pattern_over(AST::cast_to<AST::AssignmentPattern>(right->get_var()), *members, path);
    if(!lowered) {
        return 1;
    }
    right->set_var(lowered);
    return 0;
}

int StructLowering::rewrite(const AST::Node::Ptr &node, const AST::Node::Ptr &parent,
                            bool in_lvalue)
{
    if(!node) {
        return 0;
    }

    switch(node->get_node_type()) {
    case AST::NodeType::Identifier:
        return rewrite_access(AST::cast_to<AST::Identifier>(node), parent, in_lvalue);

    case AST::NodeType::Lvalue: {
        const AST::Node::ListPtr children = node->get_children();
        int ret = 0;
        for(const AST::Node::Ptr &child : *children) {
            ret |= rewrite(child, node, true);
        }
        return ret;
    }

    // Select nodes: the selected variable inherits the context, but the
    // index/bound subexpressions are rvalue even under an assignment
    // target (`mem[base + s.off] = x` reads s.off).
    case AST::NodeType::Pointer: {
        const auto &ptr = AST::cast_to<AST::Pointer>(node);
        int ret = rewrite(ptr->get_ptr(), node, false);
        ret |= rewrite(ptr->get_var(), node, in_lvalue);
        return ret;
    }

    case AST::NodeType::Partselect: {
        const auto &sel = AST::cast_to<AST::Partselect>(node);
        int ret = rewrite(sel->get_msb(), node, false);
        ret |= rewrite(sel->get_lsb(), node, false);
        ret |= rewrite(sel->get_var(), node, in_lvalue);
        return ret;
    }

    case AST::NodeType::PartselectPlusIndexed: {
        const auto &sel = AST::cast_to<AST::PartselectPlusIndexed>(node);
        int ret = rewrite(sel->get_index(), node, false);
        ret |= rewrite(sel->get_size(), node, false);
        ret |= rewrite(sel->get_var(), node, in_lvalue);
        return ret;
    }

    case AST::NodeType::PartselectMinusIndexed: {
        const auto &sel = AST::cast_to<AST::PartselectMinusIndexed>(node);
        int ret = rewrite(sel->get_index(), node, false);
        ret |= rewrite(sel->get_size(), node, false);
        ret |= rewrite(sel->get_var(), node, in_lvalue);
        return ret;
    }

    // Nested scopes: their declarations shadow enclosing bindings.
    case AST::NodeType::Block:
        return scoped_items(AST::cast_to<AST::Block>(node)->get_statements(), node);

    case AST::NodeType::ParallelBlock:
        return scoped_items(AST::cast_to<AST::ParallelBlock>(node)->get_statements(), node);

    case AST::NodeType::GenerateStatement:
        return scoped_items(AST::cast_to<AST::GenerateStatement>(node)->get_items(), node);

    case AST::NodeType::Function: {
        const auto &function = AST::cast_to<AST::Function>(node);
        return process_subroutine(function->get_args(), function->get_statements(), node, function);
    }

    case AST::NodeType::Task: {
        const auto &task = AST::cast_to<AST::Task>(node);
        return process_subroutine(task->get_args(), task->get_statements(), node, nullptr);
    }

    default: {
        int ret = 0;
        // An assignment pattern lowers against the target it is assigned to,
        // so it is handled here — before the walk reaches the pattern, whose
        // entries are then rewritten in place inside the concatenation. Both
        // positions a pattern can hold over an aggregate are covered: the
        // right-hand side of an assignment, and a declaration's initializer
        // (a net with an aggregate data type does not parse, so a net's
        // cont_assign is not reachable for one).
        if(node->is_node_category(AST::NodeType::Assign)) {
            ret |= lower_assignment_pattern(node);
        } else if(node->is_node_type(AST::NodeType::Var)) {
            ret |= lower_declaration_pattern(AST::cast_to<AST::Var>(node));
        }
        const AST::Node::ListPtr children = node->get_children();
        for(const AST::Node::Ptr &child : *children) {
            ret |= rewrite(child, node, in_lvalue);
        }
        return ret;
    }
    }
}

int StructLowering::process_subroutine(const AST::Arg::ListPtr &args,
                                       const AST::Node::ListPtr &statements,
                                       const AST::Node::Ptr &node,
                                       const AST::Function::Ptr &function)
{
    m_scopes.emplace_back();
    int ret = 0;
    // A function's aggregate return type lowers like a declaration: the
    // function name is the implicit return variable (§13.4), so
    // `fname.member = ...` resolves against its layout.
    if(function && is_aggregate(function->get_return_type())) {
        const auto &vec = lower_type(function->get_return_type(), function->get_name());
        if(!vec) {
            m_scopes.pop_back();
            return 1;
        }
        function->set_return_type(vec);
    } else if(function) {
        m_plain_function = function->get_name();
    }
    if(args) {
        for(const AST::Arg::Ptr &arg : *args) {
            ret |= register_decl(arg);
        }
    }
    if(ret == 0) {
        ret = process_items(statements, node);
    }
    m_plain_function.clear();
    m_scopes.pop_back();
    return ret;
}

int StructLowering::rewrite_access(const AST::Identifier::Ptr &ident, const AST::Node::Ptr &parent,
                                   bool in_lvalue)
{
    const auto &hier = ident->get_hier();
    const auto &labels = hier ? hier->get_labellist() : nullptr;
    if(!labels || labels->empty()) {
        return 0;
    }

    const AST::HierLabel::Ptr &root = labels->front();
    const Layout *layout = lookup(root->get_name());
    if(!layout) {
        // Inside a function its name is the return value, and what follows
        // a member of it: with a return type that has none, it would be a
        // path into the subroutine, which no later pass reads.
        if(!m_plain_function.empty() && root->get_name() == m_plain_function && !root->get_loop()) {
            const std::string &name =
                labels->size() > 1 ? (*std::next(labels->begin()))->get_name() : ident->get_name();
            LOG_ERROR_N(ident) << "'" << root->get_name() << "' has no member '" << name
                               << "': the type it returns has no members, and a path into a "
                               << "subroutine is not supported";
            return 1;
        }
        // Not a lowered declaration: an interface access or a genuine
        // hierarchical reference — later passes own it.
        return 0;
    }

    // Resolve the member path: the labels beyond the root, then the
    // identifier's own name.
    const MemberInfo *info = nullptr;
    const std::map<std::string, MemberInfo> *level = &layout->members;
    auto it = labels->begin();
    for(++it;; ++it) {
        const bool last = (it == labels->end());
        const std::string &name = last ? ident->get_name() : (*it)->get_name();
        if(!last && (*it)->get_loop()) {
            LOG_ERROR_N(ident) << "'" << root->get_name() << "." << name
                               << "': an indexed intermediate member is not legal in a "
                               << "packed aggregate";
            return 1;
        }
        const auto found = level->find(name);
        if(found == level->end()) {
            LOG_ERROR_N(ident) << "'" << root->get_name() << "' has no member '" << name << "'";
            return 1;
        }
        info = &found->second;
        level = &found->second.members;
        if(last) {
            break;
        }
    }

    // The access base: the bare declaration, through the root's index for
    // an array-of-aggregates element (`bank[i].f`).
    AST::Node::Ptr base = std::make_shared<AST::Identifier>(
        nullptr, nullptr, root->get_name(), ident->get_filename(), ident->get_line());
    if(root->get_loop()) {
        base = std::make_shared<AST::Pointer>(root->get_loop(), base, ident->get_filename(),
                                              ident->get_line());
    }

    if(!parent) {
        LOG_ERROR_N(ident) << "member access has no enclosing node";
        return 1;
    }

    // A directly enclosing select folds into the member offset instead of
    // stacking on the emitted part-select. The written index names a bit
    // of the member's DECLARED range (§7.4.2): a descending [l:r] member
    // maps bit i to vector bit lsb+(i-r); an ascending [l:r] member maps
    // bit i to vector bit msb-(i-l).
    const bool sel_parent =
        (parent->is_node_type(AST::NodeType::Pointer) &&
         AST::cast_to<AST::Pointer>(parent)->get_var() == ident) ||
        (parent->is_node_type(AST::NodeType::Partselect) &&
         AST::cast_to<AST::Partselect>(parent)->get_var() == ident) ||
        (parent->is_node_type(AST::NodeType::PartselectPlusIndexed) &&
         AST::cast_to<AST::PartselectPlusIndexed>(parent)->get_var() == ident) ||
        (parent->is_node_type(AST::NodeType::PartselectMinusIndexed) &&
         AST::cast_to<AST::PartselectMinusIndexed>(parent)->get_var() == ident);

    if(sel_parent) {
        if(info->sel == SelKind::none) {
            LOG_ERROR_N(ident) << "'" << root->get_name() << "." << ident->get_name()
                               << "': a select into this member is not supported";
            return 1;
        }
        const auto &normalize = [&](const AST::Node::Ptr &sel) -> AST::Node::Ptr {
            if(info->sel == SelKind::ascending) {
                // vector bit = msb - (i - left) = (msb + left) - i
                const std::uint64_t kappa =
                    info->msb + static_cast<std::uint64_t>(info->range_left);
                return std::make_shared<AST::Minus>(make_const(kappa, ident), sel,
                                                    ident->get_filename(), ident->get_line());
            }
            // vector bit = lsb + (i - right)
            const std::int64_t delta = static_cast<std::int64_t>(info->lsb) - info->range_right;
            if(delta == 0) {
                return sel;
            }
            if(delta > 0) {
                return std::make_shared<AST::Plus>(
                    make_const(static_cast<std::uint64_t>(delta), ident), sel,
                    ident->get_filename(), ident->get_line());
            }
            return std::make_shared<AST::Minus>(
                sel, make_const(static_cast<std::uint64_t>(-delta), ident), ident->get_filename(),
                ident->get_line());
        };
        if(parent->is_node_type(AST::NodeType::Pointer)) {
            const auto &ptr = AST::cast_to<AST::Pointer>(parent);
            ptr->set_ptr(normalize(ptr->get_ptr()));
            ptr->set_var(base);
            return 0;
        }
        if(parent->is_node_type(AST::NodeType::Partselect)) {
            const auto &sel = AST::cast_to<AST::Partselect>(parent);
            sel->set_msb(normalize(sel->get_msb()));
            sel->set_lsb(normalize(sel->get_lsb()));
            sel->set_var(base);
            return 0;
        }
        // Indexed part-selects sweep upward from the base index; on an
        // ascending member the sweep direction inverts — reject rather
        // than mis-map.
        if(info->sel == SelKind::ascending) {
            LOG_ERROR_N(ident) << "'" << root->get_name() << "." << ident->get_name()
                               << "': an indexed part-select on an ascending member is not "
                               << "supported";
            return 1;
        }
        if(parent->is_node_type(AST::NodeType::PartselectPlusIndexed)) {
            const auto &sel = AST::cast_to<AST::PartselectPlusIndexed>(parent);
            sel->set_index(normalize(sel->get_index()));
            sel->set_var(base);
            return 0;
        }
        const auto &sel = AST::cast_to<AST::PartselectMinusIndexed>(parent);
        sel->set_index(normalize(sel->get_index()));
        sel->set_var(base);
        return 0;
    }

    AST::Node::Ptr access = std::make_shared<AST::Partselect>(
        make_const(info->msb, ident), make_const(info->lsb, ident), base, ident->get_filename(),
        ident->get_line());
    // A signed member keeps its signedness in expression position
    // (§11.5.1 makes a part-select unsigned); assignment targets carry no
    // signedness semantics.
    if(info->is_signed && !in_lvalue) {
        access = std::make_shared<AST::SigningCast>(access, AST::SigningCast::SigningEnum::SIGNED,
                                                    ident->get_filename(), ident->get_line());
    }
    parent->replace(ident, access);
    return 0;
}

const StructLowering::Layout *StructLowering::lookup(const std::string &name) const
{
    for(auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it) {
        const auto found = it->find(name);
        if(found != it->end()) {
            return &found->second;
        }
    }
    return nullptr;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
