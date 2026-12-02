// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#ifndef VERIPARSE_MISC_BOM
#define VERIPARSE_MISC_BOM

#include <istream>

namespace Veriparse
{
namespace Misc
{

/**
 * Consume a UTF-8 byte order mark at the current position of @p in, if there
 * is one. The mark encodes the file, it is not source text: an editor may put
 * it in front of a file that is otherwise plain ASCII.
 *
 * @return true when a mark was consumed
 */
inline bool skip_utf8_bom(std::istream &in)
{
    static const char bom[] = {'\xEF', '\xBB', '\xBF'};
    const auto start = in.tellg();
    for(const char c : bom) {
        if(in.peek() != static_cast<unsigned char>(c)) {
            in.clear();
            if(start != std::istream::pos_type(-1)) {
                in.seekg(start);
            }
            return false;
        }
        in.get();
    }
    return true;
}

} // namespace Misc
} // namespace Veriparse

#endif
