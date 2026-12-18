#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2013-2026 Christophe Clienti
"""Write random designs that declare the same few names in every kind of scope.

The designs are legal (IEEE 1800-2017 §23.9) and read a variable only after
they wrote it, so a simulator gives the source and the flattened design the
same outputs. The output file holds a package, the modules, a top module that
instantiates them and a testbench `tb_<top>` that compares `<top>` with
`<top>_flat` on every input.

usage: scope_random.py --seed N [--modules K] [--top NAME] [--breaks] -o design.sv --bench bench.sv
"""

import argparse
import random

NAMES = ["a", "b", "t", "i", "P", "K"]
# What the passes make from those: a module may have them already.
MADE = ["t_0", "a_0", "t_i_0", "b_i_1", "t_0_0", "g__t", "P_0"]


class Scope:
    """The names visible at a point: name -> (kind, width)."""

    def __init__(self, parent=None):
        self.parent = parent
        self.names = {}

    def visible(self):
        names = dict(self.parent.visible()) if self.parent else {}
        names.update(self.names)
        return names


class Module:
    def __init__(self, rng, name, breaks):
        self.rng = rng
        self.breaks = breaks
        self.name = name
        self.lines = []
        self.functions = {}
        self.tasks = {}
        self.labels = 0
        self.label_scopes = [set()]
        self.named = False
        self.block_label = ""
        self.static = []
        self.in_process = False
        # The paths into the module that another one may read.
        self.paths = []
        # A name of the package that the module itself declares is refused
        # (ADR-0004): the scopes inside the module may declare it.
        self.used = rng.sample(NAMES, rng.randrange(1, 5))
        self.package = [n for n in NAMES if n not in self.used]

    def package_name(self):
        return f"pk::{self.rng.choice(self.package)}"

    def emit(self, depth, text):
        self.lines.append("    " * depth + text)

    # -- expressions

    def constant(self, scope, depth=1):
        names = [n for n, (k, _) in scope.visible().items() if k == "param"]
        pick = self.rng.random()
        if depth and pick < 0.3:
            op = self.rng.choice(["+", "*", "-"])
            return f"({self.constant(scope, 0)} {op} {self.constant(scope, 0)})"
        if names and pick < 0.7:
            return self.rng.choice(names)
        if pick < 0.8:
            return self.package_name()
        return str(self.rng.randrange(1, 9))

    def expr(self, scope, depth=2):
        visible = scope.visible()
        names = [n for n, (k, _) in visible.items() if k in ("param", "var", "index")]
        pick = self.rng.random()
        if depth and pick < 0.45:
            op = self.rng.choice(["+", "^", "-", "&", "|"])
            return f"({self.expr(scope, depth - 1)} {op} {self.expr(scope, depth - 1)})"
        if depth and pick < 0.5:
            sized = [n for n, (k, _) in visible.items() if k == "var"]
            if sized:
                return f"$bits({self.rng.choice(sized)})"
        if depth and self.functions and pick < 0.6:
            function = self.rng.choice(sorted(self.functions))
            args = ", ".join(self.expr(scope, 0) for _ in range(self.functions[function]))
            return f"{function}({args})"
        if pick < 0.65:
            return self.package_name()
        if depth and pick < 0.7:
            return f"pk::mix({self.expr(scope, 0)}, {self.expr(scope, 0)})"
        if names and pick < 0.95:
            return self.rng.choice(names)
        return f"8'd{self.rng.randrange(256)}"

    # -- declarations

    def declare(self, scope, depth, count, forbidden=()):
        """Declarations at the head of a block, and what gives them a value."""
        after = []
        free = [n for n in NAMES if n not in forbidden]
        chosen = self.rng.sample(free, min(count, len(free)))
        # Verilator takes a name read before its declaration in the block for
        # that declaration: a type or a value reads the others only.
        before = Scope()
        before.names = {n: v for n, v in scope.visible().items() if n not in chosen}
        for name in chosen:
            kind = self.rng.random()
            width = self.rng.choice([3, 4, 8, 8, 8, 11])
            if kind < 0.3:
                self.emit(depth, f"localparam {name} = {self.constant(before)};")
                scope.names[name] = before.names[name] = ("param", 32)
            elif kind < 0.5:
                value = self.expr(before)
                self.emit(depth, f"automatic logic [{width - 1}:0] {name} = {value};")
                scope.names[name] = before.names[name] = ("var", width)
            else:
                bound = str(width - 1)
                if self.rng.random() < 0.2:
                    sized = [n for n, (k, _) in before.names.items() if k == "var"]
                    if sized:
                        bound = f"$bits({self.rng.choice(sized)})-1"
                self.emit(depth, f"logic [{bound}:0] {name};")
                scope.names[name] = ("var", width)
                after.append(name)
        self.static = after
        for name in after:
            # The value must not read the names still without one.
            hidden = Scope()
            hidden.names = {
                n: v for n, v in scope.visible().items() if n not in after[after.index(name):]
            }
            self.emit(depth, f"{name} = {self.expr(hidden)};")

    # -- statements

    def statements(self, scope, depth, target, level, loop=False):
        for _ in range(self.rng.randrange(1, 4)):
            self.statement(scope, depth, target, level, loop)

    def body(self, scope, depth, target, level, loop=False, forbidden=()):
        inner = Scope(scope)
        named, self.named = self.named, False
        label, self.block_label = self.block_label, ""
        self.declare(inner, depth + 1, self.rng.randrange(0, 4), forbidden)
        local = list(self.static)
        # A block without a name is a scope when it has a declaration only.
        self.label_scopes.append(set() if named or inner.names else self.label_scopes[-1])
        if loop and self.breaks and self.rng.random() < 0.25:
            self.emit(depth + 1, f"if (x[{self.rng.randrange(8)}]) break;")
        self.statements(inner, depth + 1, target, level - 1, loop)
        # A static local of a named block of a process, read by the label of
        # the block from inside it.
        self.label_scopes.pop()
        if named and label and local and self.in_process:
            if self.rng.random() < 0.5:
                self.emit(depth + 1, f"{target} = {target} ^ {label}.{self.rng.choice(local)};")

    def carry(self, scope, depth, target, index):
        """A static variable that keeps its value from one iteration to the next."""
        self.named = False
        self.block_label = ""
        name = self.rng.choice([n for n in NAMES if n != index])
        self.emit(depth, f"logic [7:0] {name};")
        outer = Scope()
        outer.names = {n: v for n, v in scope.visible().items() if n != name}
        self.emit(depth, f"if ({index} == 0) {name} = {self.expr(outer)};")
        self.emit(depth, f"{name} = {name} + ({self.expr(outer)});")
        self.emit(depth, f"{target} = {target} ^ {name};")

    def label(self):
        """A label, one already used in another scope when it can be."""
        if self.rng.random() < 0.35:
            here = self.label_scopes[-1]
            label = self.rng.choice(["lb", "lc"])
            # A label no other block has is one a path can use: Verilator
            # does not tell two blocks of one label apart in a path.
            self.block_label = ""
            if label in here or self.rng.random() < 0.3:
                self.labels += 1
                label = f"blk{self.labels}"
                self.block_label = label
            here.add(label)
            self.named = True
            return f" : {label}"
        self.block_label = ""
        return ""

    def statement(self, scope, depth, target, level, loop):
        pick = self.rng.random()
        if level <= 0 or pick < 0.25:
            self.emit(depth, f"{target} = {target} ^ ({self.expr(scope)});")
        elif pick < 0.4:
            self.emit(depth, "begin" + self.label())
            self.body(scope, depth, target, level)
            self.emit(depth, "end")
        elif pick < 0.58:
            index = self.rng.choice(NAMES)
            inner = Scope(scope)
            inner.names[index] = ("index", 32)
            count = self.rng.randrange(1, 4)
            self.emit(
                depth, f"for (int {index} = 0; {index} < {count}; {index}++) begin" + self.label()
            )
            if self.in_process and self.rng.random() < 0.2:
                self.carry(inner, depth + 1, target, index)
            else:
                self.body(inner, depth, target, level, True)
            self.emit(depth, "end")
        elif pick < 0.66:
            self.emit(depth, f"repeat ({self.rng.randrange(1, 4)}) begin")
            self.body(scope, depth, target, level)
            self.emit(depth, "end")
        elif pick < 0.82:
            constant = self.rng.random() < 0.5
            cond = f"{self.constant(scope)} > 3" if constant else f"x[{self.rng.randrange(8)}]"
            self.emit(depth, f"if ({cond}) begin" + self.label())
            self.body(scope, depth, target, level)
            self.emit(depth, "end else begin" + self.label())
            self.body(scope, depth, target, level)
            self.emit(depth, "end")
        elif pick < 0.9:
            self.emit(depth, "case (x[1:0])")
            self.emit(depth, "2'd1: begin")
            self.body(scope, depth, target, level)
            self.emit(depth, "end")
            self.emit(depth, "default: begin")
            self.body(scope, depth, target, level)
            self.emit(depth, "end")
            self.emit(depth, "endcase")
        elif self.tasks:
            task = self.rng.choice(sorted(self.tasks))
            args = [self.expr(scope, 1) for _ in range(self.tasks[task])]
            self.emit(depth, f"{task}({', '.join(args + [target])});")
        else:
            self.emit(depth, f"{target} = {target} + ({self.expr(scope)});")

    # -- items

    def subroutine(self, scope, is_task, name):
        inner = Scope(scope)
        args = self.rng.sample(NAMES + ["x"], self.rng.randrange(1, 4))
        header = []
        for arg in args:
            width = 8 if arg == "x" else self.rng.choice([4, 8, 8, 10])
            inner.names[arg] = ("var", width)
            header.append(f"input logic [{width - 1}:0] {arg}")
        if is_task:
            header.append("inout logic [7:0] r")
            self.emit(1, f"task automatic {name}({', '.join(header)});")
        else:
            self.emit(1, f"function automatic logic [7:0] {name}({', '.join(header)});")
        target = "r"
        if not is_task:
            self.emit(2, "logic [7:0] r;")
        self.declare_after_head(inner, args, is_task)
        self.statements(inner, 2, target, 2)
        self.emit(2, "" if is_task else "return r;")
        self.emit(1, "endtask" if is_task else "endfunction")

    def declare_after_head(self, scope, args, is_task):
        local = Scope(scope)
        self.declare(local, 2, self.rng.randrange(0, 3), args)
        scope.names.update(local.names)
        if not is_task:
            self.emit(2, "r = x;")

    def generate(self, scope, output, label, hidden):
        """A generate block, read through its path.

        Inside an unnamed region (§27.6) it is hidden from the outside.
        """
        if hidden:
            self.emit(1, "if (1) begin")
        inner = Scope(scope)
        name = self.rng.choice(NAMES)
        loop = self.rng.random() < 0.6
        if loop:
            index = self.rng.choice([n for n in NAMES if n != name])
            self.emit(1, f"for (genvar {index} = 0; {index} < 2; {index}++) begin : {label}")
            inner.names[index] = ("param", 32)
        else:
            self.emit(1, f"if ({self.constant(scope)} > 0) begin : {label}")
        path = f"{label}[{self.rng.randrange(2)}]" if loop else label
        reads = self.generated(inner, name)
        self.emit(1, "end")
        if not loop:
            self.emit(1, f"else begin : {label}")
            # A path reads the block that is selected: both have the same.
            self.generated(inner, name, reads)
            self.emit(1, "end")
        # From outside, a path does not go into the block of a process.
        outer = [read for read in reads if not read.startswith("pr.")]
        values = " ^ ".join(f"{path}.{read}" for read in outer)
        self.emit(1, f"assign {output} = {values} ^ ({self.expr(scope)});")
        if hidden:
            self.emit(1, "end")
        elif not loop:
            self.paths.extend(f"{label}.{read}" for read in outer)

    def generated(self, scope, name, wanted=None):
        """The items of a generate block, and the paths to its variables."""
        self.emit(2, f"logic [7:0] {name};")
        value = Scope(scope)
        # An item reads the block's own name from the start of the block.
        value.names[name] = ("none", 0)
        own = [self.expr(value)]
        reads = [name]
        for kind in ("process", "block"):
            local = {"process": "pr", "block": "s"}[kind]
            known = [read for read in wanted or [] if read.startswith(local + ".")]
            if wanted is not None and not known:
                continue
            if wanted is None and self.rng.random() < 0.4:
                continue
            variable = known[0].split(".")[1] if known else self.rng.choice(NAMES)
            hidden = Scope(value)
            hidden.names[variable] = ("none", 0)
            if kind == "process":
                self.emit(2, f"always_comb begin : {local}")
                self.emit(3, f"logic [7:0] {variable};")
                self.emit(3, f"{variable} = {self.expr(hidden)};")
            else:
                self.emit(2, f"if (1) begin : {local}")
                self.emit(3, f"logic [7:0] {variable};")
                self.emit(3, f"assign {variable} = {self.expr(hidden)};")
            self.emit(2, "end")
            own.append(f"{local}.{variable}")
            reads.append(f"{local}.{variable}")
        self.emit(2, f"assign {name} = {' ^ '.join(own)};")
        return reads

    def build(self):
        scope = Scope()
        scope.names["x"] = ("var", 8)
        self.emit(0, f"module {self.name} (input logic [7:0] x, output logic [7:0] q0, q1, q2);")
        used = self.used + self.rng.sample(MADE, self.rng.randrange(0, 3))
        for name in used:
            if self.rng.random() < 0.5:
                self.emit(1, f"localparam {name} = {self.constant(scope)};")
                scope.names[name] = ("param", 32)
            else:
                self.emit(1, f"logic [7:0] {name};")
                self.emit(1, f"assign {name} = {self.expr(scope)};")
                scope.names[name] = ("var", 8)
        for index in range(self.rng.randrange(1, 3)):
            self.subroutine(scope, False, f"f{index}")
            self.functions[f"f{index}"] = self.count_args()
        for index in range(self.rng.randrange(0, 3)):
            self.subroutine(scope, True, f"s{index}")
            self.tasks[f"s{index}"] = self.count_args() - 1
        self.in_process = True
        for output in ("q0", "q1"):
            label = self.label()
            named, self.named = self.named, False
            self.emit(1, "always_comb begin" + label)
            self.label_scopes.append(set() if named else self.label_scopes[-1])
            self.emit(2, f"{output} = x;")
            self.statements(scope, 2, output, 3)
            self.label_scopes.pop()
            self.emit(1, "end")
        self.emit(1, "logic [7:0] y0, y1;")
        hidden = [self.rng.random() < 0.4 for _ in range(2)]
        # A hidden block may have the label of a process of the module too.
        self.generate(scope, "y0", self.rng.choice(["g", "lb", "lc"]) if hidden[0] else "g", hidden[0])
        # One label for both when they are not in the same region.
        self.generate(scope, "y1", "g" if any(hidden) else "h", hidden[1])
        self.emit(1, "assign q2 = y0 + y1;")
        self.emit(0, "endmodule")
        return "\n".join(self.lines) + "\n"

    def count_args(self):
        for line in reversed(self.lines):
            if "task automatic" in line or "function automatic" in line:
                return line.count("input ") + line.count("inout ")
        return 0


# Its arguments and locals hide the constants it reads by `pk::`.
PACKAGE_FUNCTION = """    localparam C0 = 23, C1 = 31, C2 = 37;
    function automatic logic [7:0] mix(input logic [7:0] C0, input logic [7:0] a);
        logic [7:0] t;
        localparam C2 = pk::C2 + 1;
        t = (a ^ pk::C0) + C2;
        for (int i = 0; i < 2; i++) begin
            logic [7:0] C1;
            C1 = t + i + pk::C1;
            t = C1 ^ C0 ^ pk::C2;
        end
        return t + pk::C0;
    endfunction
"""

BENCH = """module tb_{top};
    logic [7:0] x;
    logic [{last}:0] q, q_flat;
    int bad = 0;
    {top} source(.x(x), .q(q));
    {top}_flat flattened(.x(x), .q(q_flat));
    initial begin
        for (int value = 0; value < 256; value++) begin
            x = 8'(value);
            #1;
            for (int m = 0; m < {count}; m++)
                if (q[m*32 +: 32] !== q_flat[m*32 +: 32]) begin
                    if (bad < 10)
                        $display("module m%0d x=%h source=%h flat=%h", m, x, q[m*32 +: 32],
                                 q_flat[m*32 +: 32]);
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
    parser.add_argument("--modules", type=int, default=20)
    parser.add_argument("--top", default="scope_random")
    # Off by default: Verilator 5.054 writes C++ that does not compile for a
    # `break` beside a static variable of the process.
    parser.add_argument("--breaks", action="store_true")
    parser.add_argument("-o", "--output", required=True)
    parser.add_argument("--bench", required=True)
    args = parser.parse_args()

    rng = random.Random(args.seed)
    out = ["// Generated by scope_random.py, seed %d\n" % args.seed, "package pk;\n"]
    for value, name in enumerate(NAMES):
        out.append(f"    localparam {name} = {value * 7 + 2};\n")
    out.append(PACKAGE_FUNCTION + "endpackage\n\n")
    modules = [Module(rng, f"m{index}", args.breaks) for index in range(args.modules)]
    for module in modules:
        out.append(module.build() + "\n")
    last = args.modules * 32 - 1
    out.append(f"module {args.top} (input logic [7:0] x, output logic [{last}:0] q);\n")
    for index, module in enumerate(modules):
        low = index * 32
        out.append(
            f"    m{index} u{index} (.x(x), .q0(q[{low + 7}:{low}]), "
            f".q1(q[{low + 15}:{low + 8}]), .q2(q[{low + 23}:{low + 16}]));\n"
        )
        read = " ^ ".join(f"u{index}.{path}" for path in module.paths) or "8'd0"
        out.append(f"    assign q[{low + 31}:{low + 24}] = {read};\n")
    out.append("endmodule\n")
    with open(args.output, "w", encoding="utf-8") as design:
        design.write("".join(out))
    with open(args.bench, "w", encoding="utf-8") as bench:
        bench.write(BENCH.format(top=args.top, last=last, count=args.modules))


if __name__ == "__main__":
    main()
