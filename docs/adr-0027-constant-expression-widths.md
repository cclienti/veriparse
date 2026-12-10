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

**The same in every context** means: the expression computes one integer,
non-negative and within its own width, whatever the context. `+`, `-`,
`*`, `<<` and `**` carry the integer along; the other operators need
operands that are already such integers. `3'd2 + 3'd3` qualifies;
`3'd7 + 3'd1` (a carry), `~4'h3` (the bits a wider context adds are
inverted too) and `4'sd3 - 4'sd5` (extended with the sign, or not) do not.
An expression of plain numbers has one more form to fold to (§4).

How the passes use them:

- **`ConstantFolding`** looks at where the expression stands. In a
  self-determined position it folds. As the source of an assignment, or
  the initial value of a declaration, whose destination is a whole
  variable or net of constant width declared under the node folded with one type (`DeclaredTypes`),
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
  variables. `DeclaredTypes` gives them the width and the sign each
  variable, net and genvar is declared with, as it gives `ConstantFolding`
  the width of a destination: the value assigned is evaluated at the wider
  of its width and the variable's, then held at the variable's width and
  sign (§10.7). `logic [3:0] q; q = 300;` holds 12; a 64-bit signed
  variable given -1 holds 64 ones; a genvar is a signed integer whatever
  the number it starts from (§27.4). The statement itself keeps the
  constant that reads the same in every context when there is one
  (`q = 300`).

  `DeclaredTypes` has no scope. A name has a type when every declaration
  of that name gives the same one, so the type holds whichever declaration
  a reference binds to. Without a type (two declarations that differ, an
  array, a name that is also a function), the variable is taken as an
  integer: `evaluate_assigned`, as the arguments of a function call.
  Conditions and counts use the self-determined entry. A loop variable
  declared in the header (`for (int i = 0; ...)`) is an integer.

  A variable held at its width can wrap: `reg [3:0] k` never fails
  `k < 16`. `LoopUnrolling` stops when the loop variable takes a value a
  second time, or past the cap on unrolled iterations it shares with
  `VariableFolding` (100000, `veriflat --max-unroll-iterations`): it
  warns and leaves the loop as written.

  `VariableFolding` does the same for the loops it interprets: entering
  an iteration in a state it was in before, it gives up. Both passes
  apply the cap to `for`, `while` and `repeat` loops alike, and unroll a
  loop of exactly the cap.

  Run on a part of a module (`FsmTaskInliner` unrolls one `initial`,
  `FunctionEvaluation` folds one function), a pass does not see every
  declaration a name can bind to. Only the declarations of the outermost
  block of that part are recorded, which every reference under it binds
  to; a name declared deeper has no type. The return variable of a
  function has the return type, given by `FunctionEvaluation`.

  A declaration in an unrolled body is renamed in each iteration
  (`j_i_0`): its type is recorded again under that name, for a loop
  nested in the body. A real value assigned to an integral variable is
  rounded to the nearest integer, away from zero on a tie (§6.12.1).

## 4. Decision 3 — an unsized number is a 32-bit operand

The standard gives an unsized number (`5`, `'h10`) a width: at least 32
bits (§5.7.1), and in an expression the width of an `integer` (Table
11-21), which is 32 bits (§6.11). A plain decimal number is signed, one
with a base and no `s` is unsigned (§5.7.1). The evaluator follows it: an
unsized number is an operand of type (32, signed) or (32, unsigned), and
the rules of §2 apply. A number too large for 32 bits is as wide as it
needs.

So `-1 > 8'd5` is true (unsigned), `(4'd3 - 4'd5) / 2` is `32'h7fffffff`,
and an untyped `localparam P = 1 << 40` is 0.

What keeps the output readable:

- **An expression of plain numbers is written as a plain number.** A
  result of type (32, signed) that comes from an unsized operand is
  written `15`, which has that type.
- **Rings.** `+`, `-`, `*`, `<<` and `**` compute the same integer modulo
  the width in every context, whatever the sign of the intermediate
  values. An expression of plain numbers built from them folds anywhere to
  the plain number of that integer, negative included: `a + (W - 1)` with
  `W = 0` is `a + -1`, which every tool reads as the negation of 1 at the
  width of the context, as it read `0 - 1`. Any other operator (`/`, `%`,
  `>>`, `&`...) needs operands that are non-negative in every context; if
  not, it folds only where its context is known.
- **A negative constant written `-1` is a negation, not an operand.** A
  parameter, a variable or a function result that holds -1 is an operand
  of 32 bits, which an unsigned 64-bit expression extends with zeros where
  `-1` would be negated at 64 bits. Such a value is written with its bits:
  `localparam N = -1` is inlined as `32'shffffffff`.
- **A position is a plain number.** A bound of a range, an index, a count
  of replications and the size of a cast are read for their value alone:
  `ConstantFolding` writes `[32'd3:0]` as `[3:0]`, whether it folded the
  constant or found it written (`['d3:0]`).
- **An integer is signed whatever the number it is given.** `'h10` is
  unsigned; an `int` or `integer` parameter, a function returning one and
  a variable hold the signed 16, and are replaced by the plain number.
  A parameter without a type has the type of its value, and stays
  unsigned. `$clog2` returns an integer (§20.8.1) whatever the size and
  the base of its argument.
- **A name made of a loop value is made of the value.** A declaration in
  an unrolled loop is named `t_i_3`, and `t_i_m1` for -1, whatever the
  constant that holds the loop variable (`32'd3`, `'h3`).

Two changes make the type of an unsized number survive a round trip: the
parser reads `'d5`, unsigned, as `32'd5`, since a constant without a size
cannot tell it from the signed `5`; and the generator writes `'h10` with
its base, where it wrote the signed `16`.

An expression with a real operand is evaluated with the former operators.

## 5. Not covered

| Case | Behavior | Future home |
|---|---|---|
| a `case` mixing signed and unsigned among its expression and items | each is extended with its own sign, where the standard makes them all unsigned | give `evaluate_node_at` the sign of the context |
| the operand of a type cast (`int'(4'd15 + 4'd1)`) | folded only when it has one value in every context | evaluate it at the width of the type |
| an unsized number wider than 32 bits (`'h1_0000_0000`, `4294967296`) | as wide as it needs, as Icarus and Verilator do; the standard only says "at least 32" | — |
| a variable whose type is not known to `VariableFolding` or a loop: declared with two different types under the node the pass runs on, declared outside that node (`FsmTaskInliner` unrolls one `initial`, `FunctionEvaluation` folds one function), declared in an inner block of such a part, written through a hierarchical name, an array | taken as an integer: a negative value is a 32-bit signed operand, a number written with a base is read signed | a symbol table with scopes |
| an assignment to a part of a variable, to a concatenation, to a name declared in two scopes, or through a hierarchical name | the destination width is not used: only a constant valid in every context is folded | a symbol table in `ConstantFolding` |
| `x` and `z` digits | not evaluated, as before | — |
| a real operand | evaluated as before | — |

## 6. Tests

- `test_expression_widths`: `self_determined`, `assignment_width`,
  `any_context`, `sign`, `unsized_operand`, `function_and_no_value`,
  `size_cast`, `case_width`, `function_return_width`, `unsized_width`,
  `unsized_any_context`, `negative_parameter`, `unsized_base`,
  `integer_holder`, `lowest_integer`, `position_with_base`,
  `loop_scope_name`, `variable_declared_type`, `genvar_type`,
  `variable_two_types`, `loop_header_variable`, `loop_without_end`,
  `recursive_function_once`, `nested_loop_variable_type`,
  `real_to_integral`, `loop_unroll_cap`,
  `loop_cap_in_function_and_repeat`, `function_loop_without_end`,
  `recursive_function_fails_once`; `test_cli_max_unroll_iterations`.
- `test_expression_operators`: `UnaryLogicalNot` (one unsigned bit),
  `NoConstantValue`.
- Checked once against Icarus Verilog: 2000 random sized expressions, each
  in four contexts, simulate alike before and after folding.
- Checked once with unsized operands against Icarus Verilog and Verilator,
  12800 values: the two disagree on about 250 of the sources (`**`,
  `$bits` of an expression), and the folded output agrees with one of
  them on every value.
- `test_expression_evaluation`: `~32'h0` is `32'hffffffff`, unsigned.
- Updated reference `variable_folding_gray2bin`: an index is a plain
  number (`lut_array[0]`, formerly `lut_array[4'd0]`).
- Updated references: `constant_folding1` (the constant is all ones, not
  -1), `struct_signed0`, `struct_signed_idx0` (a signed constant holds its
  two's complement value: `-8'sd1`, formerly written `8'sd255`).
