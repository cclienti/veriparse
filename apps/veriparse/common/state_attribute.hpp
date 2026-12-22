// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_APPS_STATE_ATTRIBUTE_HPP
#define VERIPARSE_APPS_STATE_ATTRIBUTE_HPP

#include <veriparse/AST/nodes.hpp>
#include <string>

/**
 * @brief Read what goes between `(*` and `*)` on the state registers.
 *
 * One or more attributes separated by commas, each a name alone, or a name
 * and a literal: `fsm_encoding = "none", keep`.
 * @p attributes is null when the text is blank.
 *
 * @return false, after reporting why, when the text is anything else.
 */
bool parse_state_attribute(const std::string &text, bool sv_mode,
                           Veriparse::AST::Pragma::ListPtr &attributes);

#endif
