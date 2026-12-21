#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2013-2026 Christophe Clienti
#
# Random check of the loop unrolling: generate designs around loop indices,
# flatten each with veriflat, and compare it with its source in Verilator on
# random inputs. The designs hold indices declared outside their loops and read
# after them, in the process or outside it, shared by several processes, nested
# and re-stepped loops, break and continue, tasks and functions that loop,
# bodies that write their index, and struct members named like an index.
#
# It reports a design whose copy differs from its source, one veriflat fails or
# crashes on, a copy Verilator refuses, and an index written though nothing
# reads it. The exit status is 1 when there is any.
#
# Build veriflat first. Verilator must be in the PATH:
#   micromamba run -p build/env python3 scripts/loop_campaign.py
#   micromamba run -p build/env python3 scripts/loop_campaign.py --first 500 --count 60
#
# The designs, their flattened copies and the bench stay in the work directory.

import argparse
import os
import random
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VERIFLAT = os.path.join(ROOT, "build/apps/veriparse/veriflat/veriflat")
WORK_DIR = os.path.join(ROOT, "build/loop_campaign")

VERILATOR = ["verilator", "--timing", "-Wno-fatal", "-Wno-lint", "-Wno-style",
             "-Wno-MULTIDRIVEN", "-Wno-BLKSEQ", "-Wno-UNOPTFLAT", "-Wno-LATCH",
             "-Wno-BLKANDNBLK", "-Wno-COMBDLY"]


class Gen:
    """One random design; the same seed always gives the same text."""

    def __init__(self, seed, name):
        self.r = random.Random(seed)
        self.name = name
        self.tasks = []       # text of tasks / functions
        self.decls = []
        self.procs = []
        self.noread = set()   # indices nothing reads after a loop nor assigns
        self.budget = 0

    def c(self, lo, hi):
        return self.r.randint(lo, hi)

    def bit(self):
        return f"v[{self.c(0, 15)}]"

    # ---- expressions -----------------------------------------------------
    def expr(self, ctx):
        r = self.r
        opts = ["const", "v", "vsel"]
        readable = list(ctx["stepping"]) + sorted(ctx["finished"])
        if readable:
            opts += ["idx"] * 4 + ["vidx"] * 2
        if ctx["st"]:
            opts += ["st"]
        if ctx["funcs"]:
            opts += ["fn"]
        k = r.choice(opts)
        if k == "const":
            return f"16'd{self.c(1, 99)}"
        if k == "v":
            return "v"
        if k == "vsel":
            return f"{{15'd0, {self.bit()}}}"
        if k == "idx":
            n = r.choice(readable)
            self.mark_read(ctx, n)
            return f"16'({n})"
        if k == "vidx":
            n = r.choice(readable)
            self.mark_read(ctx, n)
            return f"{{15'd0, v[{n}[3:0]]}}"
        if k == "st":
            return f"{{12'd0, {ctx['st']}.{r.choice(ctx['members'])}}}"
        f = r.choice(ctx["funcs"])
        return f"{f}(v, {self.c(0, 3)})"

    def mark_read(self, ctx, n):
        # A read outside the loops that step n.
        if n not in ctx["stepping"]:
            self.noread.discard(n)

    # ---- statements ------------------------------------------------------
    def assign(self, ctx):
        a = ctx["acc"]
        k = self.r.choice(["add", "xor", "bit", "st"])
        if k == "st" and ctx["st"]:
            return [f"{ctx['st']}.{self.r.choice(ctx['members'])} = {a}[3:0] ^ 4'd{self.c(0, 15)};"]
        if k == "bit":
            return [f"{a}[{self.c(0, 15)}] = {self.bit()};"]
        op = "+" if k != "xor" else "^"
        return [f"{a} = {a} {op} {self.expr(ctx)};"]

    def block(self, ctx, depth, n=None):
        out = []
        ctx = dict(ctx)
        ctx["finished"] = set(ctx["finished"])
        for _ in range(n or self.c(1, 3)):
            out += self.stmt(ctx, depth)
        return out

    def stmt(self, ctx, depth):
        r = self.r
        kinds = ["assign"] * 3
        if depth < 3 and self.budget > 0:
            kinds += ["for"] * 4
        if depth < 4:
            kinds += ["if"]
        if ctx["scan"] and depth < 3:
            kinds += ["scan"]
        k = r.choice(kinds)
        if k == "assign":
            return self.assign(ctx)
        if k == "if":
            t = self.block(dict(ctx), depth + 1, 1)
            out = [f"if ({self.bit()}) begin"] + ["  " + s for s in t] + ["end"]
            if r.random() < 0.4:
                e = self.block(dict(ctx), depth + 1, 1)
                out += ["else begin"] + ["  " + s for s in e] + ["end"]
            return out
        if k == "scan":
            t, n = r.choice(ctx["scan"])
            if n in ctx["stepping"]:
                return self.assign(ctx)
            ctx["finished"].add(n)
            return [f"{t}();"]
        return self.forloop(ctx, depth)

    def forloop(self, ctx, depth):
        r = self.r
        self.budget -= 1
        stepping = ctx["stepping"]
        # Candidate indices: module-level ones, or a loop-local one.
        cands = [n for n in ctx["indices"] if n not in ctx["down"]]
        local = r.random() < 0.25 or not cands
        down = False
        if local:
            name = f"x{depth}"
            if name in stepping:
                return self.assign(ctx)
            decl = "int "
        else:
            name = r.choice(cands)
            decl = ""
        restep = name in stepping
        outer_bound = stepping.get(name, 0)
        bound = self.c(max(2, outer_bound), max(6, outer_bound))
        if restep:
            self.noread.discard(name)
        if not restep and not local and r.random() < 0.15:
            down = True
        fin = sorted(ctx["finished"] - {name})
        if fin and r.random() < 0.3 and not down:
            init = r.choice(fin)
            self.mark_read(ctx, init)
        else:
            init = str(self.c(0, 2))
        step = self.c(1, 2)
        if down:
            head = f"for ({decl}{name} = {bound}; {name} > 0; {name} = {name} - 1)"
        elif r.random() < 0.5:
            head = f"for ({decl}{name} = {init}; {name} < {bound}; {name} = {name} + {step})"
        else:
            head = f"for ({decl}{name} = {init}; {name} < {bound}; {name}++)"
        inner = dict(ctx)
        inner["stepping"] = dict(stepping)
        inner["stepping"][name] = bound
        inner["down"] = set(ctx["down"]) | ({name} if down else set())
        inner["finished"] = set(ctx["finished"]) - {name}
        parts = [self.stmt(inner, depth + 1) for _ in range(self.c(1, 3))]
        # Jumps and writes of the index by the body.
        extra = []
        p = r.random()
        if p < 0.3 and not restep:
            extra.append(f"if ({self.bit()}) break;")
        elif p < 0.4:
            extra.append(f"if ({self.bit()}) continue;")
        if not down and not local and r.random() < 0.1:
            self.noread.discard(name)
            w = r.choice(["direct", "task", "bump"])
            if w == "direct":
                extra.append(f"if ({self.bit()}) {name} = {name} + 1;")
            elif w == "task":
                extra.append(f"if ({self.bit()}) t_up({name}, {name});")
                ctx["need"].add("t_up")
            else:
                extra.append(f"if ({self.bit()}) bump_{name}();")
                ctx["need"].add(f"bump_{name}")
        parts.insert(self.c(0, len(parts)), extra)
        body = [line for part in parts for line in part]
        if not local:
            ctx["finished"].add(name)
        return [head + " begin"] + ["  " + s for s in body] + ["end"]

    # ---- module ----------------------------------------------------------
    def module(self):
        r = self.r
        nproc = self.c(1, 4)
        priv = [f"i{k}" for k in range(self.c(1, 3))]
        shared = [f"s{k}" for k in range(self.c(0, 2))]
        funcs = []
        need = set()
        self.noread |= set(shared)
        allidx = []
        lines = []
        # Functions with a local variable named like a module index.
        for k in range(self.c(0, 2)):
            fn = f"f{k}"
            loc = r.choice(priv + shared + ["z"])
            b = self.c(2, 5)
            funcs.append(fn)
            self.tasks += [
                f"function automatic logic [15:0] {fn}(input logic [15:0] s, input integer n);",
                f"  integer {loc};",
                "  begin",
                f"    {fn} = 16'd{self.c(0, 9)};",
                f"    for ({loc} = n; {loc} < {b}; {loc} = {loc} + 1) begin",
                f"      {fn} = {fn} + {{15'd0, s[{loc}]}};",
                f"      if (s[{loc} + 8]) break;" if r.random() < 0.5 else "",
                "    end",
                f"    {fn} = {fn} + 16'({loc});" if r.random() < 0.6 else "",
                "  end",
                "endfunction",
            ]
        outs = []
        for p in range(nproc):
            clocked = r.random() < 0.5 or bool(shared and r.random() < 0.5)
            mine = [f"p{p}_{n}" for n in r.sample(["i", "j", "k"], self.c(1, 3))]
            pool = list(mine)
            if clocked:
                pool += [s for s in shared if r.random() < 0.7]
            allidx += mine
            self.noread |= set(mine)
            st = f"st{p}" if r.random() < 0.5 else None
            members = []
            if st:
                # Members named like the indices of the process.
                members = sorted({n for n in pool[:2]})
                self.decls.append("struct packed { " + " ".join(f"logic [3:0] {m};" for m in members) +
                                  f" }} {st};")
            scan = []
            if r.random() < 0.4:
                n = r.choice(mine)
                t = f"scan{p}"
                scan.append((t, n))
                self.tasks += [
                    f"task automatic {t}();",
                    f"  for ({n} = 0; {n} < {self.c(3, 7)}; {n} = {n} + 1)",
                    f"    if ({self.bit()}) break;",
                    "endtask",
                ]
                self.noread.discard(n)
            acc = f"o{p}" if not clocked else f"a{p}"
            ctx = dict(acc=acc, stepping={}, down=set(), finished=set(), indices=pool, st=st,
                       members=members, funcs=funcs, scan=scan, need=need)
            self.budget = 5
            body = [f"{acc} = 16'd0;"]
            if st:
                body.append(f"{st} = '0;")
            for _ in range(self.c(2, 5)):
                body += self.stmt(ctx, 0)
            if st:
                body.append(f"{acc} = {acc} ^ 16'({st});")
            if clocked:
                self.decls.append(f"logic [15:0] {acc};")
                body.append(f"o{p} <= {acc};")
                head = "always @(posedge clk) begin"
            else:
                head = "always_comb begin"
            outs.append(f"o{p}")
            # Code outside the process reads the value a loop left.
            if r.random() < 0.3:
                n = r.choice(mine)
                self.noread.discard(n)
                outs.append(f"x{p}")
                self.procs += [f"assign x{p} = 16'({n});", ""]
            self.procs += [head] + ["  " + s for s in body] + ["end", ""]
        for n in sorted(need):
            if n == "t_up":
                self.tasks += ["task automatic t_up(output integer x, input integer y);",
                               "  x = y + 1;", "endtask"]
            else:
                idx = n[len("bump_"):]
                self.tasks += [f"task automatic {n}();", f"  {idx} = {idx} + 2;", "endtask"]
        lines.append(f"module {self.name}(input logic clk, input logic [15:0] v,")
        lines.append("  " + ", ".join(f"output logic [15:0] {o}" for o in outs) + ");")
        lines.append("  integer " + ", ".join(allidx + shared) + ";")
        lines += ["  " + d for d in self.decls]
        lines += ["  " + t for t in self.tasks if t]
        lines.append("")
        lines += ["  " + s for s in self.procs]
        lines.append("endmodule")
        return "\n".join(lines) + "\n", outs


def sh(cmd, timeout=None):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)


def lint(path, top):
    """The first message of Verilator when it refuses the design, or None."""
    p = sh(VERILATOR + ["--lint-only", path, "--top-module", top])
    if p.returncode == 0:
        return None
    return (p.stderr.splitlines() or ["no message"])[0][:200]


def flatten(seed, args):
    """Write one design and its copy. Return (name, outputs, findings); the
    outputs are None when there is nothing to compare."""
    name = f"g{seed}"
    gen = Gen(seed, name)
    text, outs = gen.module()
    src = os.path.join(args.work_dir, f"{name}.sv")
    flat = os.path.join(args.work_dir, f"{name}_flat.sv")
    with open(src, "w") as f:
        f.write(text)
    refused = lint(src, name)
    if refused:
        return name, None, ["source refused by Verilator: " + refused]
    try:
        p = sh([args.veriflat, "--sv", "-t", name, "--suffix", "_flat", "-o", flat, src],
               timeout=120)
    except subprocess.TimeoutExpired:
        return name, None, ["veriflat timeout"]
    if p.returncode:
        errors = [line for line in p.stderr.splitlines() if "[error]" in line]
        return name, None, [f"veriflat rc={p.returncode} {errors[0] if errors else ''}"]
    refused = lint(flat, name + "_flat")
    if refused:
        return name, None, ["copy refused by Verilator: " + refused]
    with open(flat) as f:
        copy = f.read()
    findings = []
    for n in sorted(gen.noread):
        # A loop left as written still steps its index.
        if (not re.search(rf"for\s*\([^;]*\b{n}\b", copy)
                and re.search(rf"\b{n}\s*=(?!=)", copy)):
            findings.append(f"index {n} written though nothing reads it")
    return name, outs, findings


def bench(pairs, vectors):
    """One bench that drives every source and its copy with the same inputs."""
    tb = ["module tb;", "  logic clk = 0;", "  logic [15:0] v = 0;", "  always #5 clk = ~clk;"]
    for name, outs in pairs:
        for top in (name, name + "_flat"):
            tb.append("  logic [15:0] " + ", ".join(f"{top}_{o}" for o in outs) + ";")
            tb.append(f"  {top} u_{top}(.clk(clk), .v(v), "
                      + ", ".join(f".{o}({top}_{o})" for o in outs) + ");")
    tb += ["  initial begin", f"    repeat ({vectors}) begin", "      @(negedge clk);"]
    for name, outs in pairs:
        for o in outs:
            tb.append(f"      if ({name}_{o} !== {name}_flat_{o})")
            tb.append(f"        $display(\"MISMATCH {name} {o} v=%h src=%h flat=%h\", v, "
                      f"{name}_{o}, {name}_flat_{o});")
    tb += ["      v = 16'($urandom);", "    end", "    $display(\"DONE\");", "    $finish;",
           "  end", "endmodule"]
    return "\n".join(tb) + "\n"


def simulate(pairs, args):
    """The first mismatch of each design, by name."""
    tb = os.path.join(args.work_dir, "tb.sv")
    obj = os.path.join(args.work_dir, "obj")
    with open(tb, "w") as f:
        f.write(bench(pairs, args.vectors))
    files = [tb] + [os.path.join(args.work_dir, f"{name}{suffix}.sv")
                    for name, _ in pairs for suffix in ("", "_flat")]
    p = sh(VERILATOR + ["--binary", "-O1", "-j", str(args.jobs), "--top-module", "tb",
                        "--Mdir", obj] + files)
    if p.returncode:
        sys.exit("the bench does not build:\n" + p.stderr[-3000:])
    try:
        p = sh([os.path.join(obj, "Vtb")], timeout=args.sim_timeout)
    except subprocess.TimeoutExpired:
        sys.exit("simulation timeout: a design loops forever; narrow it with --first and --count")
    if "DONE" not in p.stdout:
        sys.exit("the simulation did not end:\n" + p.stderr[-3000:])
    mismatches = {}
    for line in p.stdout.splitlines():
        if line.startswith("MISMATCH "):
            mismatches.setdefault(line.split()[1], line)
    return mismatches


def main():
    parser = argparse.ArgumentParser(description="Random check of the loop unrolling.")
    parser.add_argument("--first", type=int, default=1, help="first seed (default: 1)")
    parser.add_argument("--count", type=int, default=30, help="number of designs (default: 30)")
    parser.add_argument("--vectors", type=int, default=400, help="input vectors (default: 400)")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2),
                        help="build jobs (default: half of the cores)")
    parser.add_argument("--sim-timeout", type=int, default=60, help="seconds (default: 60)")
    parser.add_argument("--veriflat", default=VERIFLAT, help="veriflat to check")
    parser.add_argument("--work-dir", default=WORK_DIR, help="default: build/loop_campaign")
    args = parser.parse_args()

    os.makedirs(args.work_dir, exist_ok=True)
    pairs, findings = [], []
    for seed in range(args.first, args.first + args.count):
        name, outs, found = flatten(seed, args)
        findings += [f"{name}: {why}" for why in found]
        if outs:
            pairs.append((name, outs))
    if pairs:
        findings += simulate(pairs, args).values()
    for finding in findings:
        print(finding)
    print(f"designs={args.count} compared={len(pairs)} findings={len(findings)}")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
