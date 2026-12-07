# ADR-0027 — The width and the sign of a folded expression

- **Status**: Implemented (2026-12-06: `ExpressionEvaluation`,
  `ConstantFolding`, `ParamValue`, `VariableFolding`, `LoopUnrolling`,
  tests).
- **Date**: 2026-12-06
- **Scope**: both parse modes; every pass that evaluates a constant
  expression, and every tool that runs `ConstantFolding`.
- **Normative reference**: IEEE 1800-2017 §6.11 (integer data types),
  §6.24.1 (cast operator), §12.5
  (case statement), §11.4.3 Table 11-4 (power operator), §11.6 (expression bit lengths,
  Table 11-21), §11.8.1 (expression types), §11.8.2 (steps for evaluating
  an expression), §11.4.10 (shift operators), §5.7.1 (integer literal
  constants), §6.20.2 (value parameters). Checked against
  `docs/1800-2017.pdf` (2026-12-06). IEEE 1364-2005 §5.4 and §5.5 state
  the same rules.
- **Closes**: ADR-0026 §6 (the width `ConstantFolding` gives a folded
  expression; an untyped parameter whose value is an expression).

## 1. Problem

The evaluator computed every operator with a result wide enough for the
exact value: `+` returned one bit more than its operands, `*` the sum of
their widths, `>>` fewer bits. It also called a result signed as soon as
one operand was.

The standard says otherwise. The width of an expression comes from its
operands **and from its context**, and each operator works at that width:

| Source | Standard | Folded before |
|---|---|---|
| `{3'd7 + 3'd1, a}` | `{3'd0, a}`, 4 bits | `{ 4'd8, a }`, 5 bits |
| `(3'd7 + 3'd1) == 3'd0` | 1 | `1'b0` |
| `y[2:0] = (3'd7 + 3'd1) >> 1` | 0 | `3'd4` |
| `{8'hff >> 1, a}` | `{8'h7f, a}`, 9 bits | `{ 7'h7f, a }`, 8 bits |
| `y[7:0] = ~4'h3` | `8'hfc` | `4'hc` |

The value was right only where a destination wide enough received the
whole expression. Nothing reported the others.

## 2. Decision 1 — a sized expression is evaluated as the standard says

`ExpressionEvaluation` gains an evaluator for the expressions whose
operands are all sized constants. It follows §11.8.2:

1. **Type.** The width and the sign of the expression are found from its
   operands (Table 11-21, §11.8.1):

   | Operator | Width | Sign |
   |---|---|---|
   | `+ - * / % & \| ^ ^~` | the wider operand | signed when both are |
   | unary `+ - ~` | the operand | the operand |
   | `<< >> <<< >>> **` | the left operand; the right one is self-determined | the left operand |
   | `?:` | the wider branch; the condition is self-determined | signed when both branches are |
   | comparison | 1 bit; the operands take the wider of the two | unsigned |

   Anything else is an operand with its own width: a number, a select, a
   concatenation, a cast, a function call, a logical operator, a
   reduction. A function call has the width and the sign of the return
   type of the function, whatever constant its body assigned; an unsized
   value returned as an `integer` or an `int` stays unsized (§4).

2. **Value.** That type is given to the operands: each is extended to the
   width, with its sign only when the expression is signed. Each operator
   then works at that width: a carry out of it is lost, `~` inverts every
   bit of it, `>>` fills with zeros and `>>>` with the sign of a signed
   expression, a division truncates toward zero.

The constant has the width and the sign found in step 1, and holds the
value in two's complement. A division by zero, a negative exponent and a
power too large to be worth computing have no constant value: the
expression is left as written.

`!` now returns one unsigned bit; it returned the width of its operand.

The former operators crashed on a division by zero and on a negative shift
amount. They now give no constant for the first, and read a sized amount
as unsigned (§11.4.10). Their power follows Table 11-4: `0 ** 0` is 1, a
negative power of 1 or -1 is 1 or ±1, and a negative power of 0 has no
constant value.

## 3. Decision 2 — the context decides what a constant may replace

The same expression has several values (§1), so the evaluator is asked
with the context:

| Entry | Context | Result |
|---|---|---|
| `evaluate_node` | self-determined: an operand of a concatenation or a replication, an index, a range bound, the operand of a signing cast, the size of a size cast, an argument of a system function, a condition, a shift amount | the value at the expression's own width |
| `evaluate_node_at(width)` | the source of an assignment to a destination of that width; the operand of a size cast `W'(e)`, assigned to a `W`-bit vector (§6.24.1); the expression and the items of a `case`, sized to the widest of them (§12.5) | the value at the wider of the two widths (§11.6.1), as a constant of that width |
| `evaluate_any_context` | not known: beside a signal in an operator, an argument | a constant only when the value is the same in every context; otherwise nothing |
| `evaluate_assigned` | the source of an assignment whose destination width is not known | the constant of `evaluate_any_context` when there is one; otherwise the value a destination wide enough would receive |

**The same in every context** means: no operator loses a bit at the
expression's own width, and no operand or result is negative. Then a wider
context, signed or not, computes the same number. `3'd2 + 3'd3` qualifies;
`3'd7 + 3'd1` (a carry), `~4'h3` (the bits a wider context adds are
inverted too) and `4'sd3 - 4'sd5` (extended with the sign, or not) do not.

How the passes use them:

- **`ConstantFolding`** looks at where the expression stands. In a
  self-determined position it folds. As the source of an assignment, or
  the initial value of a declaration, whose destination is a whole
  variable or net of constant width declared once under the node folded,
  it folds at the wider width. Anywhere else it folds only a constant
  valid in every context, and leaves the rest as written:

  ```
  assign c = {3'd7 + 3'd1, a};      →  { 3'd0, a }
  assign y = 3'd7 + 3'd1;           →  8'd8            // y is 8 bits
  assign x = a + (3'd2 + 3'd3);     →  a + 3'd5
  assign z = a + (3'd7 + 3'd1);     →  a + (3'd7 + 3'd1)
  ```

- **`ParamValue`** evaluates the value of a typed parameter at the width
  of the type, so `localparam logic [7:0] Q = 3'd7 + 3'd1` is `8'd8`. An
  untyped parameter has the type of its value (§6.20.2), which is
  self-determined: a sized value is now inlined as that constant
  (`localparam P = 3'd7 + 3'd1` is `3'd0`), where the expression was
  inlined and widened by whatever it landed in.

- **`BranchSelection`** finds the widest of a `case` expression and its
  items, then evaluates each at that width before it compares them:
  `case (3'd7 + 3'd1) 4'd8:` matches.

- **`VariableFolding`** and the bounds of **`LoopUnrolling`** assign to
  variables whose width they do not record: they use `evaluate_assigned`
  for the value assigned, as do the arguments of a function call, and the
  self-determined entry for conditions and counts.

## 4. Decision 3 — an expression with an unsized operand is evaluated as before

The standard gives an unsized number (`5`, `'h10`) a width: at least 32
bits (§5.7.1), and in an expression the width of an `integer` (Table
11-21), which is 32 bits (§6.11). A plain decimal number is signed, one
with a base and no `s` is unsigned (§5.7.1).

This width is **not modelled**: an expression that holds an unsized number
is evaluated with the former operators, on integers without a bound, and
gives an unsized constant. This departs from the standard, and it is not a
convention of the tools, which all use 32 bits. It gives the standard's
value as long as no intermediate value leaves 32 bits and no unsigned
operand meets a negative one, which holds for the parameter computations
of a usual design (`W * 2 - 1`, `$clog2(DEPTH)`). The other cases are
listed in §5, and none of them changes with this ADR.

Modelling it needs the constant to tell `5` (signed) from `'d5`
(unsigned), which `IntConstN` does not record, and a rule to keep writing
the results unsized.

A sized operator inside such an expression takes the context's width like
the rest of it: `(3'd7 + 3'd1) + 1` is 9.

## 5. Not covered

| Case | Behavior | Future home |
|---|---|---|
| an expression with an unsized operand that overflows 32 bits (`1 << 40`, `2**32`) | the exact value, where the standard wraps at 32 bits (Table 11-21) | treat an unsized number as a 32-bit operand of the sized evaluator |
| the sign of an expression mixing an unsized and a sized operand (`-1 > 8'd5`) | compared as written, where the standard compares unsigned | same |
| a sized unsigned operation that goes below zero inside an expression with an unsized operand (`(4'd3 - 4'd5) / 2`) | the negative value is used, where the standard wraps at 32 bits unsigned | same |
| a `case` mixing signed and unsigned among its expression and items | each is extended with its own sign, where the standard makes them all unsigned | give `evaluate_node_at` the sign of the context |
| the operand of a type cast (`int'(4'd15 + 4'd1)`) | folded only when it has one value in every context | evaluate it at the width of the type |
| an assignment to a part of a variable, to a concatenation, to a name declared in two scopes, or through a hierarchical name | the destination width is not used: only a constant valid in every context is folded | a symbol table in `ConstantFolding` |
| a variable folded by `VariableFolding` keeps the width of the value assigned, not of the variable | unchanged (`TODO.rst`, 2020-05-01) | record the declared width in the state map |
| `x` and `z` digits | not evaluated, as before | — |
| a real operand | evaluated as before | — |

## 6. Tests

- `test_expression_widths`: `self_determined`, `assignment_width`,
  `any_context`, `sign`, `unsized_operand`, `function_and_no_value`,
  `size_cast`, `case_width`, `function_return_width`.
- `test_expression_operators`: `UnaryLogicalNot` (one unsigned bit),
  `NoConstantValue`.
- Checked once against Icarus Verilog: 2000 random sized expressions, each
  in four contexts, simulate alike before and after folding.
- `test_expression_evaluation`: `~32'h0` is `32'hffffffff`, unsigned.
- Updated references: `constant_folding1` (the constant is all ones, not
  -1), `struct_signed0`, `struct_signed_idx0` (a signed constant holds its
  two's complement value: `-8'sd1`, formerly written `8'sd255`).
