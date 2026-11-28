# ADR-0018 — Declarations of a dissolved generate block stay local

- **Status**: Implemented (2026-11-28: `BranchSelection`, tests, one golden).
- **Date**: 2026-11-28
- **Scope**: `BranchSelection`, so every tool running `ResolveModule`
  (`veriflat`, `verilower`, `veriobf`).
- **Normative reference** — IEEE 1800-2017 §27.5 (a conditional generate
  block, bracketed or not, "comprises a separate scope"), §27.6 (names of
  unnamed generate blocks), checked against `docs/1800-2017.pdf`
  (2026-11-28).

## 1. Problem

`BranchSelection` replaces a conditional whose condition is constant by
the statements of the selected branch, which dissolves the branch's block
into the enclosing scope. Its declarations were moved as they were. A
block declaring a name the module also declares then gave two
declarations of one name, and flattening failed with *'m' already
defined* — for an explicit declaration already in v2.0.0, and since
ADR-0006 §9 also for an implicit net, declared in the block that uses it:

```verilog
generate if (P) begin : blk  wire m;  sub u0(.a(a), .y(m));  end endgenerate
sub u1(.a(m), .y(y));   // the module's m, another net (§27.5)
```

`ScopeElevator` already renames the declarations of a named block it
dissolves (`blk__x`), but it leaves a block whose parent is a conditional
to `BranchSelection`, which alone can tell which arm survives; loop
unrolling renames each iteration's declarations (`x_g_0`). The
conditional was the one construct that dissolved a scope without
renaming.

## 2. Decision

Before splicing the selected block of a *generate* conditional,
`BranchSelection` renames the declarations the block makes itself
(attributes looked through) after the block, and the unscoped references
that bind to them:

- a named block `blk`: `x` → `blk__x`, `ScopeElevator`'s convention;
- an unnamed block: `x` → `genblk<n>__x`. The form is that of §27.6;
  `<n>` counts the unnamed blocks dissolved in the module, not the
  position of the construct §27.6 numbers, which loop unrolling has
  erased by the time branches are selected. §27.6 does make that name
  reachable hierarchically (`genblk1.m`), as a named block's is
  (`blk.m`); such references are not rewritten (§3), so the numbering
  only has to be unique;
- a name declared anywhere in the module — a subroutine's or a nested
  block's local included — is not reused: the rename takes a unique
  variant instead;
- a nested scope that declares the name again — a `begin` or `fork`
  block, a function or a task, with its arguments and a function's own
  name — keeps its own, so references inside it are left alone;
- a block that declares nothing renames nothing, so designs without
  block-local declarations flatten exactly as before.

A conditional inside a process or a subroutine (`initial`, `always*`,
`function`, `task`) is procedural: its block is spliced as before, with
no rename, so procedural code flattens exactly as it did.

Every selected generate block is renamed, whether or not a name collides, as
`ScopeElevator` and loop unrolling do: an output name then depends on the
block alone, never on what else the module declares.

Resolving a conditional walks its parent anew, and the walk already in
progress then reaches the sibling conditionals a second time. Renaming
is not idempotent, so a block is renamed once: the pass keeps the blocks
it renamed, owning them so a freed block's address cannot be mistaken
for one of them.

## 3. Consequences

- One flattener golden (`genif_same_name0`) renames `u1_q_r` to
  `u1_gen_sel__q_r`; nothing else in it changes.
- verilog-ip: `vliwrf` gains the `gen_out_reg__` prefix on the registers
  of `nrpmem`'s `if (REGISTER_OUTPUTS) begin : gen_out_reg` and nothing
  else; the other projects are unchanged.
- An instance name declared in a dissolved block is not renamed, as
  `ScopeElevator` does not rename one either; the flattener already
  makes the nets of two same-named instances unique, so such a design
  flattens.
- A function or a task declared in a dissolved block is not renamed: one
  sharing a name with a subroutine of the module still fails ("function
  f already declared"). Tracked by
  `KnownGap_ModuleFlattener.DISABLED_generate_block_function`.
- A hierarchical reference into a conditional generate block (`blk.x`),
  from inside the block or from the module, is not rewritten; it did not
  resolve before either (both flatten to an undeclared name). Tracked by
  `KnownGap_ModuleFlattener.DISABLED_generate_block_hierarchical_name`.

## 4. Alternatives rejected

- **Rename only on a collision.** Keeps more output names, but a name
  would then depend on whether something else in the module happens to
  declare it, and adding an unrelated declaration would rename the
  block's. The conventions of the two other dissolving passes rename
  unconditionally.
- **Rename in `ScopeElevator`, which already has the scope bookkeeping.**
  It runs before branches are known; renaming every arm there would work
  but spreads the rule over two passes for one construct.

## 5. Tests

`lib/test/passes/transformations/test_branch_selection.cpp`,
`PassesTransformation_BranchSelection.local_*` and `procedural_untouched`:
a named block, an unnamed block, a case arm, shadowing by a nested block
and a function argument, shadowing by a fork block, no rename without
declarations, a name taken in the module and one taken in a function,
sibling conditionals renamed once, and a procedural conditional left
alone. Mutation-tested: disabling the rename fails the `local_*` cases and
`ModuleFlattener.genif_same_name0`; dropping the shadowing check fails
`local_shadowed`; not treating a fork as a scope fails
`local_fork_shadowed`; not collecting subroutine locals fails
`local_taken_in_function`; renaming procedural blocks fails
`procedural_untouched`; dropping the once-only guard fails
`local_siblings`. End to end, designs with a block-local name that
the module also uses flatten and simulate as the original under iverilog.
