// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_DECLARED_TYPES
#define VERIPARSE_PASSES_TRANSFORMATIONS_DECLARED_TYPES

#include <veriparse/AST/nodes.hpp>
#include <cstdint>
#include <map>
#include <set>
#include <string>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * The width and the sign of the variables, nets and genvars declared under
 * a node, each under its name.
 *
 * There is no scope here: a name has a type only when every declaration of
 * that name gives the same one, so that the type holds whichever
 * declaration a reference binds to. A name that also names a function, a
 * task, a parameter or an array has none.
 */
class DeclaredTypes
{
public:
    struct Type
    {
        std::uint64_t width;
        bool is_signed;

        /// True for the type of an integer: 32 bits, signed.
        bool is_integer() const { return width == 32 && is_signed; }
    };

    void clear();

    /**
     * Record the declarations under @p node, in addition to the ones
     * already recorded.
     *
     * When @p node is a part of a module (a process, the body of a
     * function), a name may bind to a declaration outside it: only the
     * declarations of its outermost block are recorded, which every
     * reference under the node binds to. A name declared deeper has no
     * type.
     */
    void collect(const AST::Node::Ptr &node);

    /**
     * Record the declarations under @p node, a copy of statements already
     * collected whose declarations were renamed.
     */
    void collect_renamed(const AST::Node::Ptr &node);

    /**
     * Give @p name the type @p type, whatever was recorded for it.
     */
    void set(const std::string &name, const Type &type);

    /**
     * @return the type of @p name, or nullptr when it is not known
     */
    const Type *find(const std::string &name) const;

    /**
     * The constant a variable of @p type holds once assigned @p value: a
     * plain number for an integer that is not negative, the sized constant
     * otherwise. A real value is rounded to an integer first.
     *
     * @return @p value itself when it is no number, nullptr when it has
     * no integer value (infinite, not a number)
     */
    static AST::Node::Ptr held(const AST::Node::Ptr &value, const Type &type);

private:
    void collect(const AST::Node::Ptr &node, unsigned depth);
    void record(const std::string &name, const Type &type);
    void exclude(const std::string &name);

    std::map<std::string, Type> m_types;
    std::set<std::string> m_ambiguous;
    /// True when the node collected holds a whole module.
    bool m_whole = true;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
