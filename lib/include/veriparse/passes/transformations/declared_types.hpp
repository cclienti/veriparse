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
 * a node, each under its name, and the variables that are real.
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
        /// True for a real, which has no width and no sign.
        bool is_real = false;
        /// True for a shortreal, a real held in single precision.
        bool is_single = false;

        /// True for the type of an integer: 32 bits, signed.
        bool is_integer() const { return width == 32 && is_signed; }
    };

    void clear();

    /**
     * The type @p declared gives what it declares: a real, or an integral
     * type of a width known here.
     *
     * @return false when @p declared gives neither
     */
    static bool type_of(const AST::DataType::Ptr &declared, Type &type);

    /**
     * Record the declarations under @p node, in addition to the ones
     * already recorded. A name declared under the node is not read outside
     * the scope that declares it, also when the node is a part of a module:
     * ScopeResolution makes sure of it (ADR-0030 §2).
     */
    void collect(const AST::Node::Ptr &node);

    /**
     * Give @p name the type @p type, whatever was recorded for it.
     */
    void set(const std::string &name, const Type &type);

    /**
     * @return the type of @p name, or nullptr when it is not known or has
     * no width
     */
    const Type *find(const std::string &name) const;

    /**
     * @return true when @p name is known to be a real
     */
    bool is_real(const std::string &name) const;

    /// True when @p name is a shortreal of this scope.
    bool is_single(const std::string &name) const;

    /**
     * @return true when @p name is a variable whose packed width does not
     * evaluate here: a value written to it cannot be held at its width
     */
    bool has_unknown_width(const std::string &name) const;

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
    void record(const std::string &name, const Type &type);
    void exclude(const std::string &name);

    std::map<std::string, Type> m_types;
    std::set<std::string> m_ambiguous;
    std::set<std::string> m_unknown_width;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
