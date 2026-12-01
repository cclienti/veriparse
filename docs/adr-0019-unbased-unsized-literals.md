# ADR-0019 — Unbased unsized literals `'0` `'1` `'x` `'z`

- **Status**: Implemented (2026-11-30: scanner token, grammar,
  `UnbasedUnsizedConst` AST node, Verilog generator, parameter and enum
  sizing, tests).
- **Date**: 2026-11-30
- **Scope**: the SystemVerilog parse mode and every tool built on it —
  `verilower`, `veriflat`, `veriobf`, `veridump`. Verilog-1364 has no such
  literal and is unchanged.
- **Normative reference** — IEEE 1800-2017 §5.7.1 (integer literal
  constants), A.8.4 (`primary_literal`), A.8.7 (`unbased_unsized_literal`,
  footnote 48), §6.11 (integer data types), §6.19 (enumerations), §6.20.2
  (value parameters), §11.6.1 (expression bit lengths), §23.3.3.5 (arrays
  of instances), checked against `docs/1800-2017.pdf` (2026-11-30).

## 1. Problem

The scanner had no rule for `'0`, `'1`, `'x` or `'z`. Its only rule
involving an apostrophe is the based number (`8'hFF`), and until the
catch-all rule of the previous commit flex's default rule echoed the lone
`'` to stdout and dropped it. `'0` therefore parsed as the decimal `0` and
`'1` as `1`:

```
q <= '1;    →    q <= 1;      // 8-bit q: 8'h01, not 8'hFF
```

`'0` happened to keep its value, which is why the gap went unnoticed: 140
test sources use it. Once the catch-all reports the apostrophe and the
tools honour the parse status, every one of those designs is rejected.

## 2. Decision 1 — a node of its own

`'0 | '1 | 'x | 'z` (either case) is one token in SystemVerilog mode, with
no white space after the apostrophe (A.8.7, footnote 48), and one AST node:

```yaml
UnbasedUnsizedConst:
  inherit: Constant
  properties:
    value: enum(ZERO, ONE, X, Z)
```

It is not an `IntConstN`, which has a width of its own, nor an `IntConst`,
whose bits are unknown: every bit of an unbased unsized literal is the
named value, and its width is the context's (§5.7.1). Passes that switch
on the number nodes therefore never mistake it for either. In Verilog mode
the apostrophe stays a character no rule matches, and the parse fails at
its line.

## 3. Decision 2 — kept where it was written

The generator writes the literal back as `'0` `'1` `'x` `'z`. Every tool
emits SystemVerilog for a SystemVerilog input, and a literal that stays in
the expression it was written in keeps its context, hence its value: an
assignment, an operand, a case item, a port connection to a single
instance (which becomes an assignment to a wire of the port's width).

## 4. Decision 3 — sized when a parameter moves it

Inlining a parameter moves its value into every context that reads it, so
a context-sized value would change: `localparam logic [7:0] P = '1` read
by a 16-bit net must stay `16'h00FF`, not become `16'hFFFF`.
`ParameterInliner` and `LocalparamInliner` replace such a value with the
sized literal of the parameter's width before it spreads:

| declared type | width, signedness | `'1` becomes |
|---|---|---|
| `logic [W-1:0]`, `[7:0]` (range folds) | range width, per signing (§6.11) | `8'hff` |
| `int`, `integer`, `byte`, … | atom width, signed (§6.11) | `32'shffffffff` (value -1) |
| none | 1 bit, unsigned — self-determined (§5.7.1) | `1'b1` |
| `signed`, no range | 1 bit, signed | `1'sb1` |

`'0` becomes `W'd0`, `'x`/`'z` become `W'bx` / `W'bz` (a leading x or z
pads to the left). The cross-substitution between parameters holds a
literal-valued parameter back until its own range has folded, so
`localparam logic [W-1:0] P = '1` sizes with the overridden `W`, and a
second parameter reading `P` receives the sized value. An instance
override (`#(.P('1))`) is sized with the formal's type, as §6.20.2 makes
the declared type win over the override.

**The untyped case.** §6.20.2 gives an untyped parameter whose final value
is *unsized* an implementation-dependent range of at least 32 bits. That
rule is read as covering unsized numbers (`12`), which §5.7.1 itself makes
32-bit integers; the unbased unsized literal carries its own
self-determined width, 1 bit, in the same clause. A parameter's value
expression is self-determined, so an untyped `P = '1` is `1'b1`.

Refused, with an error naming the parameter:

- a literal nested in a larger value expression (`P = ~'0`): its width
  depends on the operators around it and on the parameter's type, and
  that sizing is not implemented;
- a type whose width does not fold here (a non-integral type, a range that
  depends on something not yet inlined).

## 5. Decision 4 — enum items fill the base type

`EnumElaboration` replaces an explicit `'0`/`'1`/`'x`/`'z` item value with
the sized literal of the enum's base type, `int` when unspecified (§6.19).
`'0` and `'1` then seed the auto-increment like any explicit number, so
`enum {X0 = '1, X1}` gives `X1 = 0`; `'x` and `'z` behave as any x/z item.

## 6. Consequences

- The 83 FSM goldens whose sources wrote `'0` now hold
  `UnbasedUnsizedConst` where they held `IntConstN 0`; each was checked to
  differ in nothing else.
- `ExpressionEvaluation` does not fold the literal. `'1`, `'x` and `'z`
  cannot be folded without their context. `'0` is equivalent to `1'b0`
  everywhere, but folding it would hand expressions such as `~'0` to
  `ConstantFolding`, which evaluates every operand self-determined: `~'0`
  in a 16-bit context would become `1'b1` (the same happens today to
  `~1'b0`). A `genvar i = '0` loop is therefore kept as a generate loop
  instead of being unrolled; it stays correct SystemVerilog.

## 7. Alternatives rejected

- **An `IntConstN` with a sentinel size.** Every consumer of `IntConstN`
  reads `size` as a width; a sentinel would have to be special-cased in
  all of them, and the ones that miss it would compute with a wrong width.
- **Size every literal at parse time from its assignment target.** The
  context width is only known after parameters, typedefs and structs are
  resolved, and the output would lose the form the designer wrote.
- **Cast a parameter value to its type (`T'('1)`).** Correct for any type
  (§6.24.1), but `logic [7:0]` is not a `casting_type`, so a sized literal
  is needed for ranges anyway. A parameter typed by a typedef would need
  the cast, but the grammar does not yet accept such a declaration
  (`localparam byte_t P = …` is a syntax error); the cast is the intended
  extension once it does.

## 8. Not covered

- A literal connected to an **array of instances** (`sub u[3:0] (.d('1))`)
  is measured as 1 bit and rejected by the §23.3.3.5 width rule. Whether
  it should connect to each instance is not settled by the clause.
- A literal nested in a parameter value expression (Decision 3).
- Folding, as explained in §6.

## 9. Tests

- `VerilogParserScanner.unbased_unsized` — all four values, both cases,
  written back as written; `unbased_unsized_verilog_mode` — rejected at
  its line in Verilog mode; `unbased_unsized_white_space` and
  `VerilogParserRejection.sv_unbased_unsized_two_digits` — malformed
  forms rejected.
- `PassesTransformation_UnbasedUnsized.*` — typed, untyped, signed, `int`,
  dependent-range and overridden parameters; `'x`/`'z`; the nested
  refusal; literals kept in place; enum items.
- The `verilower`/`veriflat` cosim designs that reset with `'0` build and
  pass again.
