# ADR-0025 — Hierarchical names into block scopes

- **Status**: Implemented (2026-12-05: `LoopUnrolling`, `BranchSelection`,
  `ModuleFlattener`, `OutputCheck`; tests).
- **Date**: 2026-12-05
- **Scope**: `veriflat`, and every tool that runs `LoopUnrolling` or
  `BranchSelection`.
- **Normative reference**: IEEE 1800-2017 §23.6 (hierarchical names), §23.8
  (upwards name referencing), §23.9 (scope rules), §27.5 (conditional generate constructs), §9.3.4 (block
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

## 4. Decision 3 — an instance records the names it was given

A flat name does not say where it comes from: `u.v_t` (a signal of `u`) and
`u.v.t` (a signal of the instance `v` inside `u`) both prefix to `u_v_t`,
and one of them is moved aside (ADR-0022 §5). Resolving a path from the
shape of the flat name therefore cannot be exact.

When `ModuleFlattener` flattens an instance it now records, on the node of
its instance tree, what the instance's module declares: each declaration and
each block label, as written in that module, against the name it has in the
enclosing module. The record follows every later renaming (the prefix of an
enclosing instance, a port moved aside by `bind`). A name the instance took
over from one of its own instances belongs to that instance's record.

A hierarchical name is resolved from the record, per IEEE 1800-2017 §23.6:

1. The leading labels are matched against the instance tree, as before. The
   path may start at the name of the module itself (§23.8) when nothing in
   the module has that name.
2. Each label left is looked up in the record of the last instance matched:
   - a **block label** takes its recorded name and stays in the path;
   - a **declaration** (a kept instance) takes its recorded name and ends
     the part of the path this module renamed: the labels and the name after
     it belong to another module and stay as written
     (`u.u_bb.inner` → `u_u_bb.inner`);
   - a generate block dissolved when the instance's module was resolved
     (Decision 2) leaves the path, and the name that follows it directly
     takes the name the block gave that declaration
     (`u.g.w` → `u_g__w`, `u.g.kept.z` → `u_kept.z`). `BranchSelection`
     reports those names and the instance records them: the name is not
     rebuilt as `<label>__<name>`, which is wrong when the module already
     had a `g__w` and the block's `w` was moved aside;
   - any other label names nothing the instance declares, and is an error.
     So is a block name dissolved more than once in the module.
3. The name the path ends on, when no kept instance was crossed, takes its
   recorded name (`u.blk.tmp` → `u_blk.u_tmp`).

A path that names nothing the instance declares is an error at this point:
`hierarchical reference 'u.gone': instance 'u' declares no 'gone'`. So is a
path through a block of a generate loop of the instance (§6).

**The module's own references follow the same rule.** When an instance is
prefixed, a hierarchical name written in its module (`blk.tmp`,
`u_bb.inner`, `ch.blk.tmp`) is renamed with the same reading of its labels.
Before, only the block labels were prefixed and the rest of the path was
left dangling.

## 5. Decision 4 — the output check follows a path through named blocks

`OutputCheck` bound a hierarchical name from its first label only, so a path
ending on a name its block does not declare passed. The check now records
what each named block declares and follows the path block by block:
`'gone' is not declared in block 'blk' of the output`. A step through
anything else (a kept instance) ends the check, and so does a label that is
the name of a kept instance and of a block elsewhere. The name of the module is a
legal first label (§23.8) and is followed like a block.

## 6. Not covered

| Case | Behavior | Future home |
|---|---|---|
| a declaration of an instance that nothing in its own module reads, referenced from the parent only | removed with the instance's unused logic before the parent's reference is resolved; rejected by `OutputCheck` | make outside references count as uses |
| a hierarchical *call* through a block (`g.f(x)`) | unchanged (ADR-0015, ADR-0018 §3) | with generate-block subroutines |
| a reference to a sibling block of an unrolled generate loop (`scope3.v`) | unchanged, rejected (ADR-0021 §6) | `LoopUnrolling` scope map |
| a path through an instance into a block of its generate loop (`u.gl[1].v`) | error in `ModuleFlattener`: the name `LoopUnrolling` gave the declaration is not recorded | record the unrolled names like the instance's |
| a named block inside an unrolled loop (`for … begin : gl always_comb begin : pb`) | the block is copied under the same name by each iteration; rejected by `OutputCheck` (ADR-0021: `block 'pb' is declared twice`), and so is a reference into it (`gl[0].pb.q`) | `LoopUnrolling`: rename the blocks of an iteration with its declarations |
| a path from the module name into a dissolved generate block (`m.g.w`) | not rewritten by `BranchSelection`; rejected by `OutputCheck` | skip the module's own name before matching the block |
| a path through an unnamed generate block of an instance (`u.genblk1.w`) | error in `ModuleFlattener`: the §27.6 numbering is not kept | number the unnamed blocks as §27.6 does |
| upward and `$root` references | unchanged (ADR-0006) | — |

## 7. Tests

- `test_module_flattener`: `hier_block0` (a named block and a generate
  block, from the module and through an instance, a nested generate block,
  a block of a nested instance); `generate_block_hierarchical_name`
  (formerly a disabled known gap); `hier_same_flat_name` (`u.v_t` against
  `u.v.t`); `hier_kept_instance_and_own_paths` (a kept instance on the path,
  a kept instance of a dissolved block, the module's own references, a path
  from the module name); `hier_dollar_instance_name`; `hier_err_unresolved`;
  `hier_dissolved_block_renamed` (a block declaration moved aside, a nested
  dissolved block, an unknown label).
- `test_output_check`: `output_check_path0` (one legal path, one violation),
  `output_check_module_root0` (the same from the module name),
  `output_check_instance_path0` (a kept instance named like a block).
