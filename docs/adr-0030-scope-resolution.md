# ADR-0030 — Resolve the local names before any code moves

- **Status**: Accepted (2026-12-16). Implemented.
- **Date**: 2026-12-16
- **Scope**: SystemVerilog and Verilog; every tool that runs `ResolveModule`
  (`veriflat`, `verilower`).
- **Normative reference**: IEEE 1800-2017 §3.13 (name spaces), §6.21 (scope
  and lifetime), §13.5.3 (default argument values), §20.6.2 and §20.7 (size
  and array queries), §23.9 (scope rules), A.2.8 and A.6.3 (declarations of
  a block). Checked against `docs/1800-2017.pdf` (2026-12-16).
- **Amends**: ADR-0014 §7.4 and §15 (`FsmAlphaRename`), ADR-0018 §2
  (procedural conditionals), ADR-0025 §3 and §4 (the names a block and an
  instance record).

## 1. Problem

A begin-end block, a subroutine and a generate block are scopes of their own
(§23.9): two of them may declare the same name. Most passes do not work on
scopes. They replace a name by a value, or move statements from one scope to
another, and take a name for the variable itself.

The 27 small designs below reuse a name in two scopes. They were simulated
with Verilator 5.054, the source against the output of `veriflat` built from
`master` (`9daabf18`). 8 are right and 19 are not:

| Result | Number | Example |
|---|---|---|
| wrong value, no message | 4 | a `localparam P` in a block or a function, and another in the module or in the next block |
| output that does not parse | 6 | a block local named as a `localparam` or an enumerator of the module: `3 = x;` |
| legal source refused, `'t' already defined` | 9 | two blocks, or two `for (int i ...)` loops, that declare `t` |

The first case is ordinary code:

```systemverilog
localparam P = 3;
function automatic logic [7:0] f(input logic [7:0] v);
    localparam P = 9;
    return v + P;          // v + 3 in the output
endfunction
```

In a marked process the lowering moves more code, and more goes wrong with no
message: a task is read inside its caller, and a register or a temporary is
declared in the module with a type that names something of the task
(`logic [$bits(a)-1:0] t`).

The passes involved, in the order they run:

| Pass | What it does to a scope |
|---|---|
| `LocalparamInliner`, `EnumInliner` | replace a name in the whole module |
| `ScopeElevator` | removes the blocks inside a block |
| `LoopUnrolling` | copies a body next to itself, once per iteration |
| `BranchSelection` | removes the block of a constant branch |
| `HierCallResolution` | copies a subroutine of an interface into the module |
| `FsmTaskInliner` and the lowering | put a task in its caller, and its storage in the module |

`FsmAlphaRename` was written to separate the names (ADR-0014). It runs near
the end of this list, for the marked processes only, when the scopes it needs
are already gone. Correcting it case by case did not converge: each review of
such a correction found another case.

## 2. Decision 1 — one pass makes the names unique, first

A new pass, `ScopeResolution`, runs at the head of `ResolveModule`, after
`ModuleIONormalizer` and before anything is inlined. After it, **a name
declared inside a module is declared once in it**, so a pass that works by
name is right.

- It walks the scopes of §23.9 and binds each simple name by the rule of that
  clause: from its declaration on, the innermost scope first. The items of a
  generate block have no order for the tools, nor for ADR-0018: a declaration
  is seen from the start of the block.
- The names of the module itself never change: ports, parameters, signals,
  instances, subroutines. They are its interface, and other modules may
  refer to them.
- A declaration of an inner scope keeps its name when nothing else in the
  module has it. Otherwise it takes the first free one of `t_0`, `t_1`, …,
  as `FsmAlphaRename` did. This holds for the variables and
  localparams of a block, the arguments and locals of a subroutine, the
  index of a `for` header and the declarations of a generate block.
- Every reference follows: in expressions, in types and dimensions, in the
  index expressions of a hierarchical path. A default argument value is read
  in the scope that declares the subroutine (§13.5.3).
- `pkg::x` is the declaration of the package, whatever the scopes around it
  declare (§26.3). `PackageInliner` runs before, on all the sources: it copies
  the declaration into the module and writes `x`. Where an inner scope of
  the module has an `x` of its own, it leaves a mark that the reference reads the module, and
  the pass binds it there. Without it the bare name took the local, with no
  message. The order stays: the names of the packages are names of the module,
  which the pass must see. Two packages, or a package and the module, that
  give the same name to two declarations stay an error (ADR-0004).
- Names that belong elsewhere are left alone: the port names of an instance,
  the members of a structure, the end of a hierarchical path that
  leaves the module.
- The indices of two loops that are not inside one another may share a name.
  An index is replaced inside its own loop and never read outside it, and
  nearly every design has two loops over `i`.
- The alternatives of a generate conditional may have the same name (§27.5).
  A path reads the one that is selected, so a declaration takes the same new
  name in all of them. Two blocks are alternatives only in two arms of one
  `if` or `case`: two unnamed regions may hold a block of the same name, and
  both are in the design.
- A name declared twice in one scope is illegal (§23.9): an error, which the
  pass can give exactly since no scope is lost yet. So is a local read outside
  the scope that declares it, which a pass that works by name would accept.

The map of the functions used for constant evaluation is built after this
pass.

**Hierarchical names.** `blk.t` names the declaration of one block. The pass
renames the end of the path with it. It also records, for each block by its
full path, its new label and the new names of its declarations.
`ModuleFlattener` starts from that record, so that `u.g.blk.t` written in
another module still resolves (ADR-0025 §4).

**Paths into the procedural code.** A path goes through generate blocks and
instances. Into the procedural code it has one label only: the block of a
process, found from where the path is written (`blk.t` beside the process
`blk`, or inside it for one of its own blocks). Any other is refused with an
error:

- into a subroutine, its arguments or its blocks (`put.v`, `f.t`,
  `put.blk.t`), from the module or from the subroutine itself;
- into a block of a process by more than one label (`p.blk.t`, `g.p.t`,
  `top.p.t`);
- from another module into a block of a process or into a subroutine
  (`u.blk.t`, `u.put.v`).

In the code the rule is stated once, in `path_rules.hpp`: a verdict for each
form of path, read or refused, with the error of each refusal.
`ScopeResolution` gives the verdict of a path written in the module it
resolves, `ModuleFlattener` that of each label after an instance, from the
record of that instance's module. `test_path_rules.cpp` holds one row for
each form, and fails for a verdict that has none.

§23.6 allows all of them. This is a departure from the standard, on what the
tools read: Vivado 2026.2 synthesizes the one-label form and refuses each of
the others ("cannot resolve hierarchical name"), and Verilator 5.054 does
not support a path into a block of a task. What every review of this ADR
found came from following these paths while the blocks they name are
copied, renamed and dissolved. Without them a block of the procedural code
carries nothing once the names are unique, and it can be dissolved freely.
This withdraws the part of ADR-0025 that read the block of a process through
an instance. A path written inside the block it names reads a local that is
visible there: it is replaced by the name of that local, and no later pass
has a label to follow; what follows the local is a member of it (`blk.s.hi`).
Inside a function whose return type has members (a structure, a union, a
type of the module named after one), its name followed by another one is a
member of the return value (`f.field`), not a path, whatever the function
declares by that name. With a type that has none it is a path into the
subroutine. A type parameter is not known when the names are resolved: the
name is then taken for a member, whatever the function declares, and the
lowering of the structures refuses it once the type is known to have none.

**Generate blocks.** The convention of ADR-0018 stays: the declarations of a
dissolved generate block take the name of the block (`blk__x`), whether or not
they collide. The new pass only comes before: a colliding `x` becomes `x_0`,
then `blk__x_0`.

## 3. Decision 2 — a copy gets names of its own

Unique names stay so only if the passes that copy code keep them so. One
function gives every fresh name, `UniqueDeclaration::get_numbered_identifier`:
the name when the module does not have it, or the first free one of `t_0`,
`t_1`, … A pass asks it against all the names of the module, collected when
the pass starts. Before, each pass had its own set or none: a signal of the
module called `t_i_0` was enough to fail.

**`LoopUnrolling`.** The declarations of an iteration take its suffix
(`t_i_0`), for a `for` and for a `repeat`, which renamed nothing. The new
names are recorded by the path of the iteration, and a path written in the
source (`g[0].t`, `s.g[0].t`) reads that record.

A loop body is a scope, but a static variable declared in it is one variable
for all the iterations (§6.21). It keeps one declaration when an iteration
may read it before writing it, or when it has an initial value. Otherwise
each iteration has its own, which nothing can tell apart.

An initial value needs a lifetime there. Without one, which §6.21 does not
allow, Verilator 5.054 takes it once (`int k = i * 2;` is 0 in every
iteration) and Vivado 2026.2 at each iteration: the loop is refused when it
unrolls. Two forms have one meaning and are accepted: a loop that has no
iteration, and a constant whose value reads no variable. A marked process,
and a task that only marked processes call, take the value at each entry
(ADR-0014 §6).

**Labels.** The label of a block is a name too (§3.13). The copies of a block
in a loop take the suffix, except the first. A block inside a process can
also meet another one when the scope around it goes away: `ScopeResolution`
gives the second one a new label, with the paths and the `disable`
statements that name it. The labels of the module's own processes never
change, nor those of a marked process, which name the states of the machine
(ADR-0014 §10.1).

The passes that dissolve the blocks find them by label, and
`BranchSelection` gives that label to the declarations (ADR-0018). The
generate blocks and the outermost blocks of the processes share one set of
labels in the module. A block that the module sees keeps its label. One
inside another block, or inside an unnamed region, takes a new label when a
block elsewhere has the same, unless the two are alternatives of one path; the nearest
to the module is served first. The outermost block of a marked process, whose
label names states, keeps it unless it meets another one. Nothing outside an
unnamed region names what is in it (§27.6): a path read from the module does
not look there. Since the passes that work by label would find such a block
all the same, a path whose label names only a block or a subroutine declared
in a generate block without a name is refused, from the module (`p.t`,
`g.h.w`) and from another module (`u.p.t`), whatever the block is. The
record of the blocks marks those for the reader of another module. Inside
the generate block its labels are read as any other. A name the scope
declares (a structure, an instance) is read before a block of that label
which the scope does not see.

From another module a block is read at its own path only: a label after the
instance names a block the record has at that path, or a declaration of the
instance. The label of a block that sits deeper (`u.p.t` for `u.g.p.t`) names
nothing.

**A path that starts inside a copy** (`s.t` beside the block `s`, in a
generate loop) does not say which copy it reads: `LoopUnrolling` first
completes it from the top of the module.

**`HierCallResolution`** copies a subroutine of an interface into the module.
Its arguments and locals are in the scopes of another text, so
`ScopeResolution` runs again once something was copied. On a collision the
copy takes the new name: those of the module are already recorded.

**The storage of a task** (`put_0_data`, `put_count`) that `FsmTaskInliner`
declares in the module takes its name the same way. A signal of that name was
an error. Each call has its own storage, so a path into a task that was
inlined away (`put.data`) has nothing to read: it is refused, where the
output named a block that does not exist.

**The states of a machine.** A statement that several states run is written in
the arm of each of them, all in one process. The emitter gave each arm the
same labels, which the tools refuse, and the same locals, which the pipeline
refused. `ScopeResolution` runs again once the machines are written.

## 4. Decision 3 — a removed block leaves its declarations at the head

Declarations come before statements in a block (A.6.3) and in a subroutine.
`ScopeElevator`, `LoopUnrolling` and `BranchSelection` splice a block where it
stands, which leaves a declaration after a statement: the tools refuse it.

One pass, `DeclarationHoisting`, runs after the last of them and puts the
declarations of every block and subroutine at its head. An initial value needs
care (§6.21):

- of an automatic variable, it is assigned each time the block is entered: it
  becomes an assignment, left where the declaration was;
- of a `static` one, it is assigned once, before time 0: it stays with the
  declaration.

A variable that does not say its lifetime has the one of its subroutine, or
of its module; in a process it is static, and Verilator gives its value once.
In a marked process it takes its value at each entry, as the lowering has it
(ADR-0014 §6). In the process that the lowering writes the same declaration
would be static, so the value always becomes an assignment there. The pass
runs a second time after `FsmTaskInliner`, which declares the locals of a
task after the copy of its arguments.

Names being unique, moving a declaration up cannot hide another one. The
blocks of a marked process stay in place as today (ADR-0014 §10.1), except
those that a loop or a constant branch dissolves.

## 5. Decision 4 — a type that moves does not read what stays behind

Unique names make sure that a type never reads the *wrong* variable. One case
is left: a declaration moved to the module whose type reads an argument or a
local that has no declaration there.

When the lowering moves such a declaration, a size query (§20.6.2, §20.7) of
the name is replaced by the size from its **declared type**. This is a number
when the type is constant, and the expression of the type otherwise (`W` for
`logic [W-1:0] a`). It is never the size of the value passed, nor the name of
the storage. Any other read is refused with an error that names both.

**As built.** `FsmLocalTypes` runs at the head of the lowering, before any
task is expanded, on the locals of the marked processes and on the arguments
and locals of the tasks they reach. It takes `$bits`, `$size`, `$left` and
`$right` of a name with at most one packed dimension (`$bits` with any number
of constant ones), and `type(a)`. In a larger operand of `$bits`, such as
`$bits({a[1:0], b})`, each name or select is replaced by a zero of its width:
the operand is never evaluated (§20.6.2), only its width counts.

## 6. What goes away

- `FsmAlphaRename`: §2 covers shadowing, the names of two sibling blocks and
  the names a called task takes from the module.
- The error on a type that reads a renamed argument (ADR-0014 §7.4).
- The separate renaming code of `BranchSelection` and `AnnotateDeclaration`
  where the shared binding rule replaces it.

## 7. Evidence

The 19 failing designs were given unique names by hand, as §2 would, and run
through `veriflat` from `master`, unchanged:

| Step | Right |
|---|---|
| unique names (§2) | 11 of 19 |
| and the declarations moved to the head by a script (§4) | 17 of 19 |
| the two left (`repeat`, a module signal named `t_i_0`) | need §3 |

§5 and the hierarchical names from another module were not tried.

## 8. Consequences

- Legal designs that are refused today are accepted, and the silent errors of
  §1 go away.
- Some output names change: a local that collides gets a suffix. The common
  case is an argument of a function named as a port. A design with no
  collision keeps its names. Step 1 of §9 changes 5 reference files of the
  unit tests, by a name each, and one of the 60 designs of verilog-ip that
  flatten, by the argument of three tasks.
- The output still depends on a collision for these names. ADR-0018 §4
  rejected that for generate blocks, whose names are found in waveforms and
  constraints. Block locals mostly are not, and renaming all of them would
  touch every design.

## 9. Order of the work

Each step is a commit that passes all the tests:

1. `ScopeResolution` with its own tests, then run in `ResolveModule`.
2. The names of the copies (§3).
3. The declarations at the head (§4).
4. The types that move (§5), then `FsmAlphaRename` removed.

**Tests.** The designs of §1 become cosimulations. A generator then writes
small designs that declare the same few names in every kind of scope (block,
loop, branch, function, task, generate block), with types and constants that
read them, with labels used twice, unnamed generate regions and paths from
another module. The source and the output are compared with Verilator. A fixed set
of seeds runs with the cosimulations. The cases found in the reviews of
PR #79 are added by hand: among them a constant branch that ends with
`return` before another that declares the same local, a type that reads an
argument named as a signal a called task uses, and a signal that already has
the name of the storage of a task.

## 10. Alternatives rejected

- **Leave the arguments and locals of a subroutine that keeps its own scope.**
  An argument named as a port would keep its name in the output, where §2
  writes `data_0`. But the guarantee of §2 would have an exception, and the
  passes that replace names in the whole module would each have to know about
  scopes: the example of §1 is one that did not.
- **Always rename a local, as `block__t` (ADR-0018).** The output names would
  not depend on a collision, but the locals of every design would change.

## 11. Not covered

| Case | Behaviour |
|---|---|
| a variable without an initial value, read before it is written | in an automatic scope it is new at each entry (§6.21); once its block is removed it keeps its former value, as today |
| a typedef in a block | refused by the parser, as today |
| a static variable declared in a block inside the body of a loop, which an iteration reads as the one before left it | each iteration has its own variable, as today: only the variables of the body itself are looked at |
| an explicit `static` variable with an initial value in a block inside the body of a loop | refused: its copies would each have their own |
| an initial value without a lifetime in a loop of a generate arm that is not selected | refused as in a selected arm: the loops are unrolled before the arms are chosen |
| the same in a task that a marked process and another process both call | refused |
| a path into a copy of a `repeat` body | it has no name in the source, so nothing can write it |
| a path into a subroutine, into a block of a process by more than one label, or from another module into a block of a process | refused (§2): legal by §23.6, but Vivado does not read them |
| a path from outside a generate block without a name to a block or a subroutine it declares (`p.t`, `g.h.w`, `u.p.t`) | refused: §27.6 gives it no name. A label that matches a parent module or instance (an upward reference, §23.8) and such a hidden block is refused too |
| a declaration of a generate block without a name read from another module by a path that ends on it (`u.w`) | refused, as before: the instance declares no such name |
| such a path written in a generate arm that is not selected | refused as in a selected arm: the paths are read before the arms are chosen |
| a path through the alternatives of a generate conditional, one of which is a block of a process (`g.p.t`, `p` a process in one arm and a generate block in the other) | refused, whichever is selected |
| a path inside a function that starts with its name and reads one of its locals (`f.t`) | refused as a path into a subroutine; when the return type has members it is read as a member of the return value, and refused if there is no such member. With a type parameter for return type it is read as a member, and refused by the lowering of the structures when the type has none |
| a path from another module that leaves out a generate block (`u.p.t`, `u.h.w` for a block in `g`) | refused: the instance declares no such block at that path |
| a member of a structure declared in a block of a process, read through the label of the block from outside it (`p.s.hi`) | refused: the passes that lower the structures do not follow a path. Through a generate block (`g.s.hi`) it is refused too, by the check of the output |
| a member of a structure of an instance, read from another module (`u.s.hi`) | refused: the structure is a vector once its module is resolved, and its layout is not kept for the reader. The whole of it (`u.s`, `u.s[7:4]`) is read |
| a `disable` of a named block inside another block of a process | refused: the block is dissolved and nothing is left to disable |
| a variable that only a path from another module reads | refused, as today: it is removed with the dead code before the path is followed |
| the key of an array pattern that is a constant named as a member of some structure of the module | taken for the member: the key is not renamed with the constant |
| another read of an argument or of a local in the type of a local of a marked process: `$high`, `$low`, `$increment`, a query with a dimension number, a name with unpacked dimensions | refused, naming both |
| a ranged enumerator (`enum {A[3]}`), read as `A1` | refused, as today: the names made from it are not declared in the output |
| upward and `$root` references | unchanged (ADR-0025 §6) |
| the limits of ADR-0025 §6 on a path into a generate loop | unchanged; the record of §2 is what they need |
