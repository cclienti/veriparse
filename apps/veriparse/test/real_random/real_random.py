#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2013-2026 Christophe Clienti
"""Write random constant expressions that mix real and integral values.

Each expression is placed where a value of some type receives it (ADR-0029 §3
and §4): a parameter of each type, an untyped one, an instance override, a
variable, a size or type cast, a condition, a generate condition, a constant
function call. Every place drives 64 bits of the output `q`; a real is read
through `$realtobits`, so it is compared to the last bit.

The script computes the value IEEE 1800-2017 gives each place (§11.8 for the
types and sizes, §6.12.2 for the conversions) and writes it in the testbench
`tb_<top>`, which compares it with what `<top>_flat`, the output of veriflat,
gives. A place listed in KNOWN must differ, any other must not. The source
`<top>` is compared too, and a place where the simulator differs from the
standard is printed, without failing (ADR-0029 §9).

The expressions are legal (§11.3.1, Table 11-1), have no division by zero, no
real that is infinite or not a number, and no real too large for a 64-bit
integer.

usage: real_random.py --seed N [--count K] [--top NAME] -o design.sv --bench bench.sv
"""

import argparse
import math
import random
import struct

# The places where veriflat does not give the value of the standard, for the
# seeds the tests run (ADR-0029 §1). Each step of ADR-0029 §7 removes those it
# corrects: a place listed here that gives the right value fails the test.
KNOWN = {
    1: ["sbyte_2", "cast_32"],
    2: ["function_local_3"],
    3: ["sbyte_24"],
    5: ["cast_7", "override_13", "function_real_17", "variable_29"],
    16: ["function_real_3", "int_16", "function_real_30", "intcast_38"],
}

REALS = ["0.5", "1.5", "2.5", "2.6", "3.0", "0.4", "1e1", "1.25e-1", "7.75"]
INTEGERS = ["3", "5", "-2", "4'd15", "4'd1", "8'd200", "-8'sd3", "3'sb101", "2'b11", "16'd1000",
            "-32'sd7"]
# Values that are never zero, at any width, for a divisor.
DIVISORS = ["2", "4", "2.0", "0.5", "4'd3", "-3", "1.5"]
NAMES = {"RP": 2.5, "RN": -1.5, "IP": (7, 32, True), "BP": (9, 4, False)}


# -- The value the standard gives ------------------------------------------
#
# A node is a tuple: ("lit", text), ("name", text), ("neg", a), ("not", a),
# ("bin", op, a, b), ("cond", c, a, b). An integral type is (width, signed); the
# real type is None. A literal written with a minus is the minus operator
# applied to the literal.

def literal(text):
    """The value, width and sign of an integral literal; a float for a real."""
    if "'" not in text and ("." in text or "e" in text):
        return float(text)
    negative = text.startswith("-")
    text = text.lstrip("-")
    if "'" not in text:
        value, width, signed = int(text), 32, True
    else:
        size, rest = text.split("'")
        signed = rest[0] == "s"
        rest = rest[1:] if signed else rest
        value = int(rest[1:], {"d": 10, "b": 2, "h": 16}[rest[0]])
        width = int(size) if size else 32
    return (-value if negative else value), width, signed


def leaf(node):
    if node[0] == "lit":
        return literal(node[1])
    return NAMES[node[1]]


def type_of(node):
    """The self-determined type of @p node (§11.6.1, §11.8.1)."""
    kind = node[0]
    if kind in ("lit", "name"):
        value = leaf(node)
        return None if isinstance(value, float) else value[1:]
    if kind == "neg":
        return type_of(node[1])
    if kind == "not":
        return (1, False)
    if kind == "cond":
        a, b = type_of(node[2]), type_of(node[3])
        if a is None or b is None:
            return None
        return (max(a[0], b[0]), a[1] and b[1])
    op, a, b = node[1], type_of(node[2]), type_of(node[3])
    if op in ("<", "<=", ">", ">=", "==", "!=", "&&", "||"):
        return (1, False)
    if a is None or b is None:
        return None
    if op == "**":
        return a
    return (max(a[0], b[0]), a[1] and b[1])


def wrap(value, width, signed):
    value &= (1 << width) - 1
    if signed and value >> (width - 1):
        value -= 1 << width
    return value


def to_integer(value):
    """A real converted to an integer: the nearest, away from zero on a tie (§6.12.2)."""
    magnitude = math.floor(abs(value) + 0.5)
    return -magnitude if value < 0 else magnitude


def truth(node):
    """The value of @p node used as a condition: a real is true when not 0.0."""
    if type_of(node) is None:
        return real_value(node) != 0.0
    return self_value(node) != 0


def self_value(node):
    """An integral @p node at its own width and sign."""
    width, signed = type_of(node)
    return wrap(int_value(node, width, signed), width, signed)


def as_real(node):
    """@p node converted to real: an integral one is self-determined first (§11.8.2)."""
    if type_of(node) is None:
        return real_value(node)
    return float(self_value(node))


def compare(op, left, right):
    return int({"<": left < right, "<=": left <= right, ">": left > right, ">=": left >= right,
                "==": left == right, "!=": left != right}[op])


def int_value(node, width, signed):
    """The bits of an integral @p node at the width and sign propagated to it (§11.8.2)."""
    kind = node[0]
    if kind == "lit" and node[1].startswith("-"):
        return wrap(-int_value(("lit", node[1][1:]), width, signed), width, False)
    if kind in ("lit", "name"):
        value, own, own_signed = leaf(node)
        # Extended with its sign only when the type propagated is signed.
        bits = value & ((1 << own) - 1)
        if signed and own_signed:
            bits = wrap(bits, own, True)
        return wrap(bits, width, False)
    if kind == "neg":
        return wrap(-int_value(node[1], width, signed), width, False)
    if kind == "not":
        return 0 if truth(node[1]) else 1
    if kind == "cond":
        return int_value(node[2] if truth(node[1]) else node[3], width, signed)
    op, a, b = node[1], node[2], node[3]
    if op in ("&&", "||"):
        left, right = truth(a), truth(b)
        return int(left and right) if op == "&&" else int(left or right)
    if op in ("<", "<=", ">", ">=", "==", "!="):
        ta, tb = type_of(a), type_of(b)
        if ta is None or tb is None:
            # The operands have the type real: an integral one is sized by
            # itself, then converted (§11.8.2).
            return compare(op, as_real(a), as_real(b))
        w, s = max(ta[0], tb[0]), ta[1] and tb[1]
        return compare(op, wrap(int_value(a, w, s), w, s), wrap(int_value(b, w, s), w, s))
    left = wrap(int_value(a, width, signed), width, signed)
    if op == "**":
        return wrap(left ** self_value(b), width, False)
    right = wrap(int_value(b, width, signed), width, signed)
    if op == "+":
        result = left + right
    elif op == "-":
        result = left - right
    elif op == "*":
        result = left * right
    else:
        result = abs(left) // abs(right) * (1 if (left < 0) == (right < 0) else -1)
    return wrap(result, width, False)


def real_value(node):
    """A real @p node."""
    kind = node[0]
    if kind in ("lit", "name"):
        return leaf(node)
    if kind == "neg":
        return -real_value(node[1])
    if kind == "cond":
        return as_real(node[2] if truth(node[1]) else node[3])
    op, a, b = node[1], as_real(node[2]), as_real(node[3])
    if op == "+":
        return a + b
    if op == "-":
        return a - b
    if op == "*":
        return a * b
    if op == "/":
        return a / b
    return a ** b


def assigned(node, width, signed):
    """@p node given to an integral variable of @p width (§10.8, §11.8.3)."""
    if type_of(node) is None:
        return wrap(to_integer(real_value(node)), width, signed)
    own, own_signed = type_of(node)
    return wrap(int_value(node, max(width, own), own_signed), width, signed)


def bits(value):
    return struct.unpack(">Q", struct.pack(">d", value))[0]


def sane(value):
    return math.isfinite(value) and abs(value) < 2.0 ** 62


# -- The design -------------------------------------------------------------

def render(node):
    kind = node[0]
    if kind in ("lit", "name"):
        return node[1]
    if kind == "neg":
        return f"(-({render(node[1])}))"
    if kind == "not":
        return f"(!{render(node[1])})"
    if kind == "cond":
        return f"({render(node[1])} ? {render(node[2])} : {render(node[3])})"
    return f"({render(node[2])} {node[1]} {render(node[3])})"


def reals_in(node):
    """Every real value @p node computes, the branches not taken included."""
    if node[0] in ("lit", "name"):
        return []
    out = [real_value(node)] if type_of(node) is None else []
    for child in node[1:]:
        if isinstance(child, tuple):
            out.extend(reals_in(child))
    return out


class Module:
    def __init__(self, rng, top, count):
        self.rng = rng
        self.top = top
        self.count = count
        self.items = []
        self.places = []
        self.expected = []
        self.functions = set()

    def leaf(self):
        rng = self.rng
        pick = rng.random()
        if pick < 0.4:
            return ("lit", rng.choice(REALS))
        if pick < 0.8:
            return ("lit", rng.choice(INTEGERS))
        return ("name", rng.choice(list(NAMES)))

    def tree(self, depth):
        rng = self.rng
        if depth == 0 or rng.random() < 0.25:
            return self.leaf()
        kind = rng.random()
        left = self.tree(depth - 1)
        if kind < 0.45:
            return ("bin", rng.choice(["+", "-", "*"]), left, self.tree(depth - 1))
        if kind < 0.55:
            return ("bin", "/", left, ("lit", rng.choice(DIVISORS)))
        if kind < 0.6:
            # A small power of a value that is never zero or negative.
            base = rng.choice(["2.0", "1.5", "3", "2"])
            exponent = rng.choice(["2", "-1", "0.5"] if "." in base else ["2", "3", "0"])
            return ("bin", "**", ("lit", base), ("lit", exponent))
        if kind < 0.68:
            return ("neg", left)
        if kind < 0.8:
            op = rng.choice(["<", "<=", ">", ">=", "==", "!="])
            return ("bin", op, left, self.tree(depth - 1))
        if kind < 0.88:
            return ("bin", rng.choice(["&&", "||"]), left, self.tree(depth - 1))
        if kind < 0.92:
            return ("not", left)
        return ("cond", self.tree(depth - 1), left, self.tree(depth - 1))

    def expression(self):
        """A tree whose reals are all finite and small enough to convert."""
        while True:
            node = self.tree(self.rng.choice([1, 2, 3]))
            try:
                if all(sane(value) for value in reals_in(node)):
                    return node
            except (ZeroDivisionError, OverflowError):
                pass

    def place(self, name, value):
        self.places.append(name)
        self.expected.append(value & ((1 << 64) - 1))
        low = 64 * (len(self.places) - 1)
        return f"q[{low + 63}:{low}]"

    def add(self, index):
        rng = self.rng
        node = self.expression()
        e = render(node)
        kind = rng.choice(["real", "int", "byte", "sbyte", "untyped", "override", "variable",
                           "cast", "intcast", "condition", "generate", "function_real",
                           "function_int", "function_local", "function_if", "realtime"])
        name = f"{kind}_{index}"
        if kind in ("real", "variable", "realtime"):
            # A parameter of type realtime is not parsed (ADR-0029 §10): the
            # synonym of real (§6.12) is tried on a variable.
            target = {"real": "localparam real", "variable": "real",
                      "realtime": "realtime"}[kind]
            self.items.append(f"{target} P{index} = {e};")
            self.items.append(f"assign {self.place(name, bits(as_real(node)))} = "
                              f"$realtobits(P{index});")
        elif kind in ("int", "byte", "sbyte", "cast"):
            # A size cast gives what a variable of that width holds (§6.24.1).
            width, signed, declaration = {
                "int": (32, True, f"localparam int P{index} = {e};"),
                "byte": (8, False, f"localparam logic [7:0] P{index} = {e};"),
                "sbyte": (8, True, f"localparam byte P{index} = {e};"),
                "cast": (16, False, f"localparam logic [15:0] P{index} = 16'({e});"),
            }[kind]
            self.items.append(declaration)
            self.items.append(f"assign {self.place(name, assigned(node, width, signed))} = "
                              f"64'(P{index});")
        elif kind == "untyped":
            # Its type is the one of its value (§6.20.2).
            self.items.append(f"localparam P{index} = {e};")
            self.items.append(f"localparam real R{index} = P{index};")
            self.items.append(f"assign {self.place(name, bits(as_real(node)))} = "
                              f"$realtobits(R{index});")
        elif kind == "override":
            # An override of a typed parameter is an assignment-like context
            # (§10.8).
            value = as_real(node) * 1.5 + assigned(node, 32, True)
            self.items.append(f"{self.top}_leaf #(.P({e}), .I({e})) u{index} "
                              f"(.y({self.place(name, bits(value))}));")
        elif kind == "intcast":
            value = float(assigned(node, 32, True))
            self.items.append(f"localparam real P{index} = real'(int'({e}));")
            self.items.append(f"assign {self.place(name, bits(value))} = $realtobits(P{index});")
        elif kind == "condition":
            self.items.append(f"localparam logic [7:0] P{index} = ({e}) ? 8'd1 : 8'd2;")
            self.items.append(f"assign {self.place(name, 1 if truth(node) else 2)} = "
                              f"64'(P{index});")
        elif kind == "generate":
            target = self.place(name, 1 if truth(node) else 2)
            self.items.append(f"if ({e}) begin : g{index} assign {target} = 64'd1; end\n"
                              f"    else begin : h{index} assign {target} = 64'd2; end")
        elif kind == "function_real":
            self.functions.add("fr")
            other = self.expression()
            value = as_real(node) * 2 + as_real(other)
            self.items.append(f"localparam real P{index} = fr({e}, {render(other)});")
            self.items.append(f"assign {self.place(name, bits(value))} = $realtobits(P{index});")
        elif kind == "function_int":
            self.functions.add("fi")
            value = wrap(to_integer(as_real(node)), 32, True)
            self.items.append(f"localparam int P{index} = fi({e});")
            self.items.append(f"assign {self.place(name, value)} = 64'(P{index});")
        elif kind == "function_local":
            self.functions.add("fl")
            a = assigned(node, 32, True)
            r = float(abs(a) // 4 * (1 if a >= 0 else -1))
            b = wrap(to_integer(r * 3), 8, False)
            value = wrap(to_integer(b + r), 32, True)
            self.items.append(f"localparam int P{index} = fl({e});")
            self.items.append(f"assign {self.place(name, value)} = 64'(P{index});")
        else:
            self.functions.add("fc")
            a = as_real(node)
            value = 1 if a != 0.0 else (2 if a > 0.5 else 3)
            self.items.append(f"localparam logic [7:0] P{index} = fc({e});")
            self.items.append(f"assign {self.place(name, value)} = 64'(P{index});")

    def build(self):
        for index in range(self.count):
            self.add(index)
        last = 64 * len(self.places) - 1
        out = [f"module {self.top}_leaf #(parameter real P = 0.0, parameter int I = 0)\n"
               f"    (output logic [63:0] y);\n"
               f"    assign y = $realtobits(P * 1.5 + I);\n"
               f"endmodule\n\n"]
        out.append(f"module {self.top} (output logic [{last}:0] q);\n")
        out.append("    localparam real RP = 2.5;\n")
        out.append("    localparam real RN = -1.5;\n")
        out.append("    localparam int IP = 7;\n")
        out.append("    localparam logic [3:0] BP = 4'd9;\n")
        if "fr" in self.functions:
            out.append("    function automatic real fr(input real a, input real b);\n"
                       "        return a * 2 + b;\n"
                       "    endfunction\n")
        if "fi" in self.functions:
            out.append("    function automatic int fi(input real a);\n"
                       "        return a;\n"
                       "    endfunction\n")
        if "fl" in self.functions:
            # A real local, and an integral one given a real.
            out.append("    function automatic int fl(input int a);\n"
                       "        real r;\n"
                       "        logic [7:0] b;\n"
                       "        r = a / 4;\n"
                       "        b = r * 3;\n"
                       "        return b + r;\n"
                       "    endfunction\n")
        if "fc" in self.functions:
            # A real as the condition of an if.
            out.append("    function automatic logic [7:0] fc(input real a);\n"
                       "        if (a) return 8'd1;\n"
                       "        return a > 0.5 ? 8'd2 : 8'd3;\n"
                       "    endfunction\n")
        for item in self.items:
            out.append(f"    {item}\n")
        out.append("endmodule\n")
        return "".join(out), last


BENCH = """module tb_{top};
    logic [{last}:0] q, q_flat;
    int bad = 0;
    {top} source(.q(q));
    {top}_flat flattened(.q(q_flat));
    localparam string PLACES[{count}] = '{{{places}}};
    localparam bit KNOWN[{count}] = '{{{known}}};
    localparam logic [63:0] EXPECTED[{count}] = '{{{expected}}};
    initial begin
        #1;
        for (int k = 0; k < {count}; k++) begin
            if (q[k*64 +: 64] !== EXPECTED[k])
                $display("SIMULATOR %s source=%h standard=%h", PLACES[k], q[k*64 +: 64],
                         EXPECTED[k]);
            if (q_flat[k*64 +: 64] !== EXPECTED[k]) begin
                $display("%s %s flat=%h standard=%h", KNOWN[k] ? "KNOWN" : "DIFF", PLACES[k],
                         q_flat[k*64 +: 64], EXPECTED[k]);
                if (!KNOWN[k]) bad++;
            end else if (KNOWN[k]) begin
                $display("NOW EQUAL %s: remove it from KNOWN", PLACES[k]);
                bad++;
            end
        end
        if (bad != 0) $fatal(1, "DIVERGED %0d times", bad);
        $display("EQUIVALENT");
        $finish;
    end
endmodule
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=int, required=True)
    parser.add_argument("--count", type=int, default=40)
    parser.add_argument("--top", default="real_random")
    parser.add_argument("-o", "--output", required=True)
    parser.add_argument("--bench", required=True)
    args = parser.parse_args()

    module = Module(random.Random(args.seed), args.top, args.count)
    text, last = module.build()
    known = KNOWN.get(args.seed, [])
    missing = [place for place in known if place not in module.places]
    if missing:
        parser.error(f"seed {args.seed}: no place {missing}, which KNOWN lists")
    with open(args.output, "w", encoding="utf-8") as design:
        design.write(f"// Generated by real_random.py, seed {args.seed}\n" + text)
    with open(args.bench, "w", encoding="utf-8") as bench:
        bench.write(BENCH.format(
            top=args.top, last=last, count=len(module.places),
            places=", ".join(f'"{place}"' for place in module.places),
            known=", ".join("1'b1" if place in known else "1'b0" for place in module.places),
            expected=", ".join(f"64'h{value:016x}" for value in module.expected)))


if __name__ == "__main__":
    main()
