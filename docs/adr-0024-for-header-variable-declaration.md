# ADR-0024 — The variable a `for` header declares

- **Status**: Implemented (2026-12-05: `ForStatement.var_decl`, grammar,
  generator, `OutputCheck`, tests).
- **Date**: 2026-12-05
- **Scope**: both parse modes (the grammar accepts the forms in both), every
  tool that prints a loop: `veriflat`, `veridump`, `veriobf`, `verilower`.
- **Normative reference**: IEEE 1800-2017 §12.7.1 (the `for` loop), A.6.8
  (`for_variable_declaration`), §27.4 and A.4.2 (`genvar_initialization`),
  checked against `docs/1800-2017.pdf` (2026-12-05).
- **Amends**: ADR-0021 (the loop rule of `OutputCheck`), ADR-0022 §7 (the
  gap is closed).

## 1. Problem

The parser read `for (int i = 0; …)`, `for (integer i = 0; …)` and
`for (genvar i = 0; …)` as the assignment `i = 0` and forgot the keyword.
The tree therefore held a loop over a name nothing declares, and the
generator printed `for (i = 0; …)`.

A loop that is unrolled disappears, so the loss did not show. It showed
wherever a loop is printed:

- `veriflat` keeps a loop whose bound is not constant: its output used an
  undeclared `i` (rejected by `OutputCheck` since ADR-0021);
- `veridump` and `veriobf` print every loop: `for (genvar i …)` came out
  without its `genvar`.

## 2. Decision — record the declaration on the loop

```yaml
ForStatement:
  properties:
    var_decl: enum(NONE, GENVAR, INT, INTEGER)
```

`pre` stays the initial assignment. `var_decl` says that the name it
assigns is declared by the header, and with which keyword. `NONE` means the
variable is declared outside the loop. The generator writes the keyword
back in front of the assignment, so the loop round-trips as written.

**Why a property and not a declaration node.** The passes already find the
loop variable from `pre` (`NameResolution`, `LoopUnrolling`,
`VariableFolding`), and they are right to: the variable is local to the loop
(§12.7.1) and has no other declaration site. A `Variable` child would be a
second declaration-shaped node that every pass collecting, hoisting or
removing declarations would have to learn to leave alone. The property
restores exactly what was lost, and no pass has to change.

**Why an enum.** The grammar accepts these three spellings only; the
property covers what can be parsed. A full `data_type` in the header
(`for (logic [3:0] i = 0; …)`, several variables) needs a grammar extension
and then a `DataType` child, not more enum values.

**Renaming.** When an instance is flattened, a name is renamed wherever it
is written. A loop variable has no declaration to rename, so it keeps its
name unless a declaration of the same name is renamed in the same module.
In that case the header and the body are renamed together: the loop stays
consistent and still shadows the outer name.

## 3. Consequences

- `OutputCheck` binds a header-declared variable inside its loop (a genvar
  as a constant, `int`/`integer` as a variable). A loop over a variable that
  is neither declared by the header nor around the loop is reported by the
  ordinary rule: `'i' is not declared in the output`. The dedicated
  loop-variable message of ADR-0021 is gone.
- `veriflat` now writes a kept `for (int i = 0; i < n; i++)` loop as valid
  text instead of refusing it.
- Existing golden files that hold a loop over an outer variable are
  unchanged: a missing `var_decl` reads as `NONE`.

## 4. Not covered

| Feature | Behavior | Future home |
|---|---|---|
| a full data type in the header (`for (int unsigned i = 0; …)`, `for (logic [3:0] i = 0; …)`) | parse error | grammar + `DataType` child |
| several variables or several steps (`for (int i = 0, j = 0; …; i++, j++)`) | parse error | grammar |
| a value declared in a `for` header shadowing a typedef in `$bits(name)` | resolves to the typedef (ADR-0020 §5) | bind loop names in `TypedefInliner` |

## 5. Tests

- `test_verilog` / `test_verilog_generator`: `sv_for_decl0` (the three
  keywords next to loops over outer variables; parse and round trip).
- `test_module_flattener`: `for_kept0` (a kept loop in the top module and in
  a flattened instance, the loop variable shadowing a signal).
- `test_output_check`: `output_check_loop0` (a kept header-declared loop is
  self-contained).
