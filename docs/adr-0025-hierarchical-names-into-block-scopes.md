# ADR-0025 — Hierarchical names into block scopes

- **Status**: Implemented (2026-12-05: `LoopUnrolling`, `BranchSelection`,
  `ModuleFlattener`, `OutputCheck`; tests).
- **Date**: 2026-12-05
- **Scope**: `veriflat`, and every tool that runs `LoopUnrolling` or
  `BranchSelection`.
- **Normative reference**: IEEE 1800-2017 §23.6 (hierarchical names), §23.9
  (scope rules), §27.5 (conditional generate constructs), §9.3.4 (block
  names), checked against `docs/1800-2017.pdf` (2026-12-05).
- **Amends**: ADR-0006 §"Hierarchical resolution" (the flatten-time
  mechanism), ADR-0018 §3 (the hierarchical-name gap is closed), ADR-0021
  (one more rule), ADR-0022 §7 (the `u.blk.tmp` gap is closed).

## 1. Problem

A hierarchical name may go through a block scope: a named `begin`/`end`
block (`blk.tmp`) or a generate block (`g.w`), alone or after an instance
path (`u.blk.tmp`, `u.g.w`). None of the four forms survived flattening.

| Written | Came out as | Cause |
|---|---|---|
| `blk.tmp` (named block) | `tmp_`, undeclared | `LoopUnrolling` maps every named block to a rename suffix, for the blocks an unrolled loop duplicates. It applied the mapping to a block outside any loop too, whose declarations it does not rename. |
| `g.w` (generate block) | `w_`, undeclared | same, and `BranchSelection` renamed the declaration to `g__w` without touching the references that go through `g` (the gap recorded in ADR-0018 §3). |
| `u.blk.tmp`, `u.g.w` | unchanged, dangling | `ModuleFlattener` resolved a path only when every label named an instance. |

Since ADR-0021 these were rejected by `OutputCheck` rather than written.

## 2. Decision 1 — a block that is not unrolled keeps its references

`LoopUnrolling` records the block scopes that stand outside every unrolled
loop. A hierarchical name whose path is one of them is left as written: the
block is still in the tree under its own name, with its declarations.
References into the blocks of an unrolled loop (`gen[2].w`) are rewritten as
before.

## 3. Decision 2 — a dissolved generate block takes its references along

`BranchSelection` dissolves the selected block of a generate conditional and
renames its declarations (`w` → `g__w`, ADR-0018). It now records, per
dissolved block name, the new name of each declaration, and rewrites the
hierarchical names of the module once the walk is done:

- `g.w` becomes the flat name `g__w`;
- a longer path loses the dissolved label and goes on: `g.inner.v` becomes
  `inner.v`, then `inner__v` when `inner` is dissolved too; `g.blk.tmp`
  becomes `blk.tmp`.

A block name dissolved more than once in a module is ambiguous: its
references are left alone and `OutputCheck` reports them. An indexed label
is left to `LoopUnrolling`.

## 4. Decision 3 — an instance path may go on into a scope of the instance

`ModuleFlattener` matches the leading labels of a path against the instance
tree, as before. Labels may now be left over:

- if `<path>_<last label>__<name>` is a declaration of the flattened module,
  the path ended in a generate block dissolved when the instance's module
  was resolved (Decision 2): the reference becomes that flat name
  (`u.g.w` → `u_g__w`);
- otherwise the scope is still there (a named block, a kept instance). The
  path is kept, and every name on it is prefixed like every other name of
  the instance (`u.blk.tmp` → `u_blk.u_tmp`).

Names moved aside by a collision (ADR-0022 §5) are followed in both cases.

## 5. Decision 4 — the output check follows a path through named blocks

`OutputCheck` bound a hierarchical name from its first label only, so a path
ending on a name its block does not declare passed. The check now records
what each named block declares and follows the path block by block:
`'gone' is not declared in block 'blk' of the output`. A step through
anything else (a kept instance) ends the check.

## 6. Not covered

| Case | Behavior | Future home |
|---|---|---|
| a declaration of an instance that nothing in its own module reads, referenced from the parent only | removed with the instance's unused logic before the parent's reference is resolved; rejected by `OutputCheck` | make outside references count as uses |
| a hierarchical *call* through a block (`g.f(x)`) | unchanged (ADR-0015, ADR-0018 §3) | with generate-block subroutines |
| a reference to a sibling block of an unrolled generate loop (`scope3.v`) | unchanged, rejected (ADR-0021 §6) | `LoopUnrolling` scope map |
| upward and `$root` references | unchanged (ADR-0006) | — |

## 7. Tests

- `test_module_flattener`: `hier_block0` (a named block and a generate
  block, from the module and through an instance, a nested generate block,
  a block of a nested instance); `generate_block_hierarchical_name`
  (formerly a disabled known gap).
- `test_output_check`: `output_check_path0` (one legal path, one violation).
