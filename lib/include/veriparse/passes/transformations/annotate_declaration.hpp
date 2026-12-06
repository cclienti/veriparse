// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_PASSES_TRANSFORMATIONS_ANNOTATE_DECLARATION
#define VERIPARSE_PASSES_TRANSFORMATIONS_ANNOTATE_DECLARATION

#include <veriparse/AST/nodes.hpp>
#include <veriparse/passes/transformations/transformation_base.hpp>

#include <functional>
#include <regex>
#include <string>
#include <set>
#include <map>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

/**
 * This pass provides an annotation scheme of declaration within a
 * module. It can ignore declarations related to an
 * Input/Output/Inout.
 */
class AnnotateDeclaration : public TransformationBase
{
    typedef std::map<std::string, std::string> ReplaceDict;

public:
    using NameAdjuster =
        std::function<std::string(const std::string &original, const std::string &renamed)>;

    /**
     * Default constructor. The default search pattern is
     * "^.*$" and the default replace pattern is "$&".
     */
    AnnotateDeclaration();

    /**
     * Constructor with the regex search (c++11 format) and
     * replace pattern.
     */
    AnnotateDeclaration(const std::string &search, const std::string &replace, bool ignore_io);

    /**
     * Set the regex search (c++11 format) and replace
     * pattern.
     */
    void set_search_replace(const std::string &search, const std::string &replace);

    /**
     * @brief Give each new name a last say: @p adjust receives the name as
     * declared and the name the search/replace produced, and returns the
     * one to use, for instance to steer it away from names already taken.
     */
    void set_name_adjuster(NameAdjuster adjust);

private:
    /**
     * @return zero on success
     */
    virtual int process(AST::Node::Ptr node, AST::Node::Ptr parent) override;

    /**
     * @return zero on success
     */
    int get_declaration_names(const AST::Node::Ptr node, ReplaceDict &replace_dict,
                              const std::set<std::string> &excluded_names);

    /**
     * @return zero on success
     */
    int annotate_names(AST::Node::Ptr node, ReplaceDict &replace_dict);

private:
    bool m_ignore_io;
    std::regex m_search;
    std::string m_replace;
    NameAdjuster m_adjust;
};

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse

#endif
