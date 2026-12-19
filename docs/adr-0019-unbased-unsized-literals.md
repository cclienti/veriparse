# ADR-0019 — Unbased unsized literals `'0` `'1` `'x` `'z`

- **Status**: Implemented (2026-11-30: scanner token, grammar,
  `UnbasedUnsizedConst` AST node, Verilog generator, parameter and enum
  sizing, tests. 2026-12-01, after review: nested and unresolved parameter
  values cast to the parameter's width, comparisons and generate `case`
  items evaluated, `genvar i = '0`, task arguments sized, output ports).
  Amended 2026-12-19: §6.1, the literal folded outside a comparison.
- **Date**: 2026-11-30
- **Scope**: the SystemVerilog parse mode and every tool built on it —
  `verilower`, `veriflat`, `veriobf`, `veridump`. Verilog-1364 has no such
  literal and is unchanged.
- **Normative reference** — IEEE 1800-2017 §5.7.1 (integer literal
  constants), A.8.4 (`primary_literal`), A.8.7 (`unbased_unsized_literal`,
  footnote 48), §6.11 (integer data types), §6.19 (enumerations), §6.20.2
  (value parameters), §6.24.1 (cast operator), §11.6.1 (expression bit
  lengths), §12.5 (case statement), §13.3 (tasks), §23.3.3.2 (port
  connection rules for variables), §23.3.3.5 (arrays of instances),
  checked against `docs/1800-2017.pdf` (2026-11-30, 2026-12-01).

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
instance input (which becomes an assignment to a wire of the port's
width). An output port connects to a variable, a net or a concatenation
(§23.3.3.2): the flattener refuses a literal there, as it refuses any
other constant.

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

Two cases do not fit a sized literal, and use a cast instead, which
returns what an `[n-1:0]` vector holds once assigned its operand
(§6.24.1) — so every context-sized literal inside the operand fills `n`:

- **a range that does not fold yet** — a `genvar`, or a parameter inlined
  later: `localparam logic [i:0] M = '1` becomes a size cast whose width
  is an expression over the bounds, `|i - 0| + 1`, written as a `?:`;
  after unrolling, each block reads `1'('1)`, `2'('1)`, …;
- **a literal nested in a larger value** (`~'0`, `SEL ? '1 : '0`): the
  whole value is cast, `8'(~'0)`, wrapped in `signed'()` for a signed
  type, so it keeps the parameter's width wherever it lands. Untyped,
  the width is the whole expression's own, which the literal inside it
  depends on: refused.

Also refused, with an error naming the parameter: a non-integral type,
and a type with a non-range packed dimension.

## 5. Decision 4 — enum items fill the base type

`EnumElaboration` replaces an explicit `'0`/`'1`/`'x`/`'z` item value with
the sized literal of the enum's base type, `int` when unspecified (§6.19).
`'0` and `'1` then seed the auto-increment like any explicit number, so
`enum {X0 = '1, X1}` gives `X1 = 0`; `'x` and `'z` behave as any x/z item.

## 6. Decision 5 — evaluated where the other side sets the width

`ExpressionEvaluation` sizes a literal operand of a comparison (`==`,
`!=`, `===`, `!==`, `<`, `<=`, `>`, `>=`) to the other operand: both are
sized to the wider of the two (§11.6.1), and a lone literal is one bit.
`BranchSelection` sizes a literal generate `case` item to the longest of
the case expression and the items (§12.5). So `if (P == '1)` and
`case (MODE) '0: …` resolve as written. An item that does not evaluate at
all no longer falls through to `default`, which could elaborate the wrong
branch: the generate `case` is kept unresolved. `LoopUnrolling` starts
`genvar i = '0` at 0, the one value independent of the variable's width.

An input formal is copied in at the start of a task (§13.3): when
`FsmTaskInliner` substitutes a constant actual for the formal, a literal
actual first takes the formal's width (`put('1)` with `input logic [7:0]
a` reads `8'hff` in the body); when that width is unknown, the formal
keeps its capture register.

### 6.1 Amended 2026-12-19 — folded where its context is known

The sized evaluator of ADR-0027 types `'0` and `'1` as any other operand:
one unsigned bit when self-determined, every bit of its context set to
its value otherwise (§5.7.1). `'0` is 0 in every context and folds
anywhere a number does. `'1` folds where the width of its context is
known, an assignment to a declared destination, a cast, a typed parameter,
or a self-determined operand, and is left as written beside a signal
and where the destination's width is not known.
A bare literal is not an expression of the evaluator and stays where it
is written. In a self-determined position inside an expression, a
condition, a shift amount or an exponent, it is one bit. `'x` and `'z` are not evaluated.

The reason §7 gave for not folding is gone: `ConstantFolding` no longer
evaluates every operand self-determined, but replaces an expression by a
constant only where that constant holds in every context, or else at the
width of the destination (ADR-0027). `~'0` assigned to 16 bits folds to
`16'hffff`.

A conditional operator evaluates only the operand it selects
(§11.4.11). An expression the sized evaluator cannot type goes to the
older one; there, when the operand selected has no value, the call in
the other one is not evaluated and the expression is left as written: a
recursive function such as `x ? 1 + f(x - 1) : 'x` stops at once instead
of running to the call depth limit. When the operand selected has a
value, the other one is still evaluated, as the result takes its width
from it.

## 7. Consequences

- The 83 FSM goldens whose sources wrote `'0` now hold
  `UnbasedUnsizedConst` where they held `IntConstN 0`; each was checked to
  differ in nothing else.
- Outside a comparison, `ExpressionEvaluation` does not fold the literal.
  `'1`, `'x` and `'z` cannot be folded without their context. `'0` is
  equivalent to `1'b0` everywhere, but folding it would hand expressions
  such as `~'0` to `ConstantFolding`, which evaluates every operand
  self-determined: `~'0` in a 16-bit context would become `1'b1` (the
  same happens today to `~1'b0`). The size casts of Decision 3 are not
  folded either, and stay in the output. *Superseded by §6.1 for `'0`
  and `'1`: `8'(~'0)` folds to `8'hff`.*

## 8. Alternatives rejected

- **An `IntConstN` with a sentinel size.** Every consumer of `IntConstN`
  reads `size` as a width; a sentinel would have to be special-cased in
  all of them, and the ones that miss it would compute with a wrong width.
- **Size every literal at parse time from its assignment target.** The
  context width is only known after parameters, typedefs and structs are
  resolved, and the output would lose the form the designer wrote.
- **Cast a parameter value to its type (`T'('1)`).** Correct for any type
  (§6.24.1), but `logic [7:0]` is not a `casting_type`, so ranges take a
  size cast or a sized literal. A parameter typed by a typedef would need
  the type cast, but the grammar does not yet accept such a declaration
  (`localparam byte_t P = …` is a syntax error); the cast is the intended
  extension once it does.
- **Refuse every nested literal and unresolved range.** The first version
  did; `SEL ? '1 : '0` and generate-local parameters sized by a `genvar`
  are common, and worked (by luck, for `'0`) before the literal existed.

## 9. Not covered

- A literal connected to an **array of instances** (`sub u[3:0] (.d('1))`)
  is measured as 1 bit and rejected by the §23.3.3.5 width rule. Whether
  it should connect to each instance is not settled by the clause.
- A literal nested in the value of an untyped parameter (Decision 3).
- Folding `'x` and `'z` outside comparisons: the evaluator has no
  unknown value (§6.1). `'1` beside a signal, whose width is not known.

## 10. Tests

- `VerilogParserScanner.unbased_unsized` — all four values, both cases,
  written back as written; `unbased_unsized_verilog_mode` — rejected at
  its line in Verilog mode; `unbased_unsized_white_space` and
  `VerilogParserRejection.sv_unbased_unsized_two_digits` — malformed
  forms rejected.
- `PassesTransformation_UnbasedUnsized.*` — typed, untyped, signed, `int`,
  dependent-range, `genvar`-range and overridden parameters; `'x`/`'z`;
  nested values cast, and refused when untyped; literals kept in place;
  enum items and the enum width bound; generate `if`/`case` selection and
  an unresolved `case`; `genvar i = '0`; a task argument.
- `PassesTransformation_ModuleFlattener.flat_err_output_unbased0` — a
  literal on an output port is refused.
- `test_flat_param_map_unbased` — a `--sv` `-p` value `'1`.
- The `verilower`/`veriflat` cosim designs that reset with `'0` build and
  pass again.
- §6.1: `PassesTransformation_ExpressionWidths.unbased_unsized_operand` —
  `~'0` and `'1 - 8'd3` at the width of the destination, `'0` beside a
  signal, `'1` left there, a self-determined operand, a shift amount and
  an exponent;
  `PassesTransformation_ExpressionEvaluation.unbased_unsized_unknown_width`
  — `'1` not folded where the width is not known;
  `PassesTransformation_FunctionEvaluation.conditional_recursion_unbased_unsized`
  and `.conditional_recursion_unknown_operand` — a recursion that ends on
  `'0`, `'1` or `'x`, and on a `?:` with the literal as its condition; `.conditional_unselected_named_type` — a call not
  selected, of a return type the evaluator does not size, still gives the
  result its width, and a literal compared with it takes that width; `PassesTransformation_UnbasedUnsized.nested_literal_cast`
  — the size casts of Decision 3 folded.
