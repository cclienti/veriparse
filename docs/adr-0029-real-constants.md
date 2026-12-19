# ADR-0029 — Real numbers in constant expressions

- **Status**: Accepted (2026-12-19); proposed 2026-12-16.
- **Date**: 2026-12-16
- **Scope**: both parse modes; every pass that evaluates a constant
  expression or reads its result, and the printing of a real constant.
- **Normative reference**: IEEE 1800-2017 §6.12.1 (operators and real
  numbers), §6.12.2 (conversion), §6.20.2 (value parameters), §6.24.1
  (cast operator), §11.3.1 (operators with real operands), §11.4.11
  (conditional operator), §11.8.1 and §11.8.2 (expression types, steps for
  evaluating an expression). Checked against `docs/1800-2017.pdf`
  (2026-12-16).
- **Amends**: ADR-0026 §2 (the value a parameter holds), ADR-0027 §2 and §3
  (the evaluator and its entries), ADR-0014 §6.1 and §7.4 (a real in a
  marked process).

## 1. Problem

No part of the evaluator knows that an expression is real. The type is
read from the node that holds the value, an `IntConstN` or a `FloatConst`.
Measured on `master` (`9daabf18`), the source and the output of `veriflat`
simulated with Verilator 5.054:

| Source, with `assign o` 32 bits wide | Expected | Flattened |
|---|---|---|
| `localparam real P = 3;` `o = P / 2 * 100` | 150 | 100 |
| `localparam real P = 5;` `o = P / 2` | 3 | 2 |
| `localparam real P = 4'd15 + 4'd1;` `o = P` | 0 | 16 |
| `localparam real P = -8'd1;` `o = P` | 255 | 4294967295 |
| `localparam real P = 2;` `o = P ** 3 + P ** -1 * 4` | 10 | 8 |
| `localparam int N = 2.6;` `o = {N, 1'b0}` | 6 | refused: a real in a concatenation |
| `localparam logic [3:0] N = 2.6;` `o = {N, 4'd0}` | 48 | refused, same |
| `localparam real P = 1.5;` `o = {P > 1, 1'b0}` | 2 | refused, same |

The first five are silent. There are three causes:

1. **The declared type is lost.** A `real` given an integer holds an
   integer.
2. **There are two evaluators.** `SizedExpression` (ADR-0027) knows the
   width and the sign of every operand but no real. An expression with one
   goes to the former operators, which have no notion of context.
3. **Each reader converts for itself.** About thirty places test whether a
   result is an `IntConstN`. A `FloatConst` is rounded in some, truncated
   in others (`evaluate_node(node, mpz_class &)`) and not recognised in the
   rest.

They hold each other up: an integer held by a `real` works as a condition,
a range or a cast *because* it is still an integer. Correcting the first
cause alone makes such a value reach readers that do not know reals. The
three are corrected together, in the order of §7.

## 2. Decision 1 — real is a type of the evaluator

`SizedExpression::Type` is either an integral type (a width and a sign, as
today) or real. The rules of ADR-0027 §2 are completed:

| Expression | Type | Operands |
|---|---|---|
| `+ - * / **`, unary `+ -`, with a real operand | real (§11.3.1) | an integral one is self-determined, then converted to real (§11.8.2) |
| `?:` with a real branch | real (§11.4.11) | the same, for the branch selected; the condition does not count (§11.3.1) |
| `< <= > >= == !=` with a real operand | 1 bit, unsigned | compared as reals |
| `! && \|\|` | 1 bit, unsigned | a real is true when it is not 0.0 |
| `% & \| ^ ~ << >> === !==`, a reduction, with a real operand | none: not allowed on reals (Table 11-1) | an error that names the operator (§8, question 2) |
| a concatenation or a replication with a real operand | none: not allowed on reals (§11.4.12) | the same |

So `4'd15 + 4'd1 + 1.5` is 1.5: the sum of the integers is computed on 4
bits first.

The branch `?:` does not select still gives its type, and a call in it is
not evaluated (ADR-0028 §3): a function that returns a real has the type
real.

A result that is infinite or not a number (`1.0 / 0.0`) is no constant: the
expression is left as written, as an integer division by zero is.

The former operators are no longer used for an expression with a real.

## 3. Decision 2 — a reader asks for what it needs

A pass no longer looks at the node a result is stored in. It calls the
entry for what it needs, and the evaluator converts:

| Need | Read by | A real gives |
|---|---|---|
| an integer of a width and a sign | a typed parameter, a variable, a formal, a function result, `W'( )`, `int'( )` | the nearest integer, away from zero on a tie (§6.12.2), then held at that width |
| a real | a `real` parameter, variable, formal, function result | itself; an integral value is self-determined, then converted |
| a truth value | `if`, `?:`, `for`, `while`, a `generate` condition, `! && \|\|` | true when not 0.0: 0.4 is true |
| a count | `repeat` | the nearest integer |
| a position | a range, an index, a replication count, the size of a cast | the integer when the value is whole; otherwise an error (§8, question 1) |
| the constant that replaces an expression | `ConstantFolding` | a real constant |

`evaluate_node(node, mpz_class &)`, which truncates, is removed: each of
its users is one of the rows above.

A real that is not whole, read as a position, stops the run: the evaluator
logs the error where the expression stands and throws `IllegalExpression`,
which `veriflat`, `verilower` and `veriobf` catch to exit with an error. A
reader cannot then go on with a value it should not have, whatever it does
when an expression does not evaluate.

Once done, `FloatConst` is named in the passes only by the evaluator and by
the code that copies or prints nodes.

## 4. Decision 3 — a `real` holds a real

`DeclaredTypes` records that a name is real, next to the width and the sign
of the others. A value is converted to the type of what receives it, in one
place, for all of these:

- a parameter or a localparam, its override by an instance included;
- a variable, its initial value and the variable of a loop;
- a formal and the result of a function;
- a constant actual of a task.

An untyped parameter keeps the type of its value (§6.20.2).

This replaces the last line of the table of ADR-0026 §2 for `real`, and the
rows of ADR-0026 §2 and §6 that leave a real given to an integer as
written: `localparam int N = 2.6` holds 3.

`realtime` is a synonym of `real` (§6.12). A `shortreal` is rounded to
single precision when it is stored.

The conversion to a real is `ExpressionEvaluation::evaluate_as_real`: the
value is evaluated at its own width and sign, then converted, as §11.8.2
reads an integral operand of a real operator. A real variable, a real loop
variable, a real formal (bound as a variable initialised to its argument)
and the result of a real function take their value through it, and a
`shortreal` rounds it to single precision. An integral formal evaluates its
argument at its own width (§10.8), as an integral variable does.
`DeclaredTypes::type_of` reads the type of a declaration and of a function
result alike. An `int` parameter given a call that returns a real holds the
integer that rounds it, since no cast is written for an `int`.

## 5. Decision 4 — what is printed is legal and exact

- A real is printed with the fewest digits that read back as the same
  value, with an exponent when needed. Today it has 17 decimals whatever
  its size: `1e-20` is printed `0.00000000000000000`, which is zero, and
  `2.6` is printed `2.60000000000000009`.
- `inf` and `nan` are never printed (§2).
- No pass writes a size cast around a real (§6.24.1 pads or truncates an
  integral value). A pass that needs an integer rounds a constant, and
  otherwise refuses the expression with an error that names the target.

The printer takes the fewest significant digits that read back as the same
double, written plain or with an exponent, whichever is shorter, and adds
`.0` to a whole value: a real literal has digits on both sides of its
point, or an exponent (§5.7.2, Annex A.8.7). It finds them with the
streams of the classic locale, not `std::to_chars`, which macOS lacks for a
double below 13.3; a large whole number is then written with those digits
and zeros after them, `123456789012345680000.0`, where `to_chars` writes
every digit of the exact integer. No pass
makes an infinity or a NaN; a literal too large for a double, `1e400`, is
one when it is read, and is printed by its bits,
`$bitstoreal(64'h7ff0000000000000)`, a constant function (§20.5) that
reads as the same value.

The size casts written by passes are those of `TypedefInliner` (a cast to
an integral typedef), `StructLowering` (a member of an assignment pattern,
and its default) and `ParamValue::convert` (a parameter value that does
not fold yet). `ParamValue::is_real_expression` tells whether the operand
is real, from the names declared real in the module (one declaration each
once the inner scopes are resolved, ADR-0030), the functions that return a
real and the system functions of §20.8. The first two round a real
constant and refuse any other real; the third writes no cast, so a
parameter that reads a kept real parameter stays declared, and its
declaration converts the value.

## 6. Decision 5 — a real in a marked process is a constant

There is no hardware for a real computed at run time. In a process marked
`veriparse_fsm`:

- a `real` local or `input` formal with a constant value is replaced by
  that constant where it is read;
- any other value is an error that names the local or the formal. Today
  the local becomes a one-bit wire, with no message;
- a value assigned to a register that mixes a signal and a real formal
  (`q <= a + k`) is accepted only when no pass has to cast it (§5).

A branch with no wait is copied as written, its `real` locals included.

Two places write such a cast. `FsmTaskInliner` holds the actual of an
integral input formal in a capture register: a real actual computed at run
time is refused there, naming the task and the formal.
`ImplicitFsmElaboration::as_held_by` gives a later reader the value a
target holds, at its width: a real constant is rounded, and any other real
is refused, naming the target. A value that goes through a wire of the
process (a temporary, a copy-out) is converted by the wire's continuous
assignment, and is accepted.

## 7. Order of the work

Each step is one commit that passes the whole test suite. Steps 1 to 3 do
not change what an expression without reals gives: the output of every
design of the repository is compared, as text, with the one of `master`.

1. **The comparison** (§9), with the failures of `master` listed as known.
2. **The entries of §3**, and every reader moved to one of them.
3. **The evaluator** (§2), then the former operators removed for reals.
4. **The declared types** (§4).
5. **The printing** (§5). It changes the text of the reference files that
   hold a real.
6. **The marked processes** (§6).

Steps 2 and 3 come before step 4 for the reason given in §1.

## 8. Questions, decided on 2026-12-19

1. **A real in a range or an index.** The standard prohibits a real index
   (§6.12.1), and Verilator refuses `[W-1:0]` with `parameter real W = 4`.
   `master` accepts it. *Decided*: a whole value is accepted, so that no
   design that flattens today stops; any other is an error. This departs
   from §6.12.1 for the whole values only, as `master` does today; Verilator
   refuses them.
2. **An operator that does not take reals** (`P % 2`). *Decided*: an error
   that names the operator, not a warning. The expression is not legal
   (Table 11-1), and leaving it as written would hand the problem to the
   tool that reads the output. The concatenation and the replication of a
   real (§11.4.12) are refused the same way.

## 9. Tests

- **Comparison with Verilator.** A script generates modules from a fixed
  seed: expressions that mix real and integral constants of several widths
  and signs, in each position of the table of §3 and each declaration of
  §4. The source and the output of `veriflat` are simulated and must print
  the same values. Expressions Verilator refuses are not generated. A fixed
  set runs with the `cosim` tests; a larger one is run by hand.
- **Unit tests** for each row of §2 and §3, and for each line of §1.
- **Marked processes**: a reference for the constants, an error test for
  each refusal of §6.

A value where Verilator and the standard differ is settled by the standard,
and recorded here.

The script (`apps/veriparse/test/real_random/real_random.py`) computes the
value the standard gives each place, from §11.8 for the types and sizes and
§6.12.2 for the conversions, and the testbench compares the output of
`veriflat` with it. The source is simulated too: a place where Verilator
differs from the standard is printed, and does not fail the test. The places
`veriflat` gets wrong are listed in the script for the seeds the tests run;
each step of §7 removes those it corrects, and a place listed that gives the
right value fails the test.

Verilator 5.054 differs from the standard in these, measured on
2026-12-19; `veriflat` follows the standard:

| Source | Standard | Verilator | Rule |
|---|---|---|---|
| `localparam real P = 1.5 + (8'sd253 + 0)` | -1.5 | 254.5 | an integral operand of a real operator is sized by itself, its operands extended with their sign (§11.8.2) |
| `localparam real P = (-7 / -3) + 0.5` | 2.5 | 0.5 | the same: the division is signed |
| `((16'd1000 / 4'd3) + -(2'b11)) - 7.5`, to `logic [7:0]` | 82 | 86 | the same: `-(2'b11)` is computed on 16 bits |
| `.I(2'b11 + 4'd15)` for `parameter int I` | 18 | 2 | an override of a typed parameter is an assignment-like context (§10.8), as the value of a `localparam` is |

A comparison with a real operand sizes each integral operand by itself,
then converts it: its operands have the type real (the second exception of
§11.8.2), so the first exception applies to them. Verilator does the same.

## 10. Not covered

| Case | Behavior | Future home |
|---|---|---|
| arithmetic on `shortreal` operands only | computed in double precision, rounded when stored, where §11.3.1 gives a `shortreal` result | — |
| `$rtoi`, `$itor`, `$ceil`, `$ln` and the other real functions | left as a call, as today: the tool that reads the output evaluates it | `ExpressionEvaluation` |
| `shortreal` or `realtime` as the type of a parameter | a syntax error, as today | parser |
| a real in a struct or an array | not evaluated, as today | — |
| a real computed at run time under a cast to a typedef or in a member of an assignment pattern | refused with an error: no size cast converts it, and no keyword type of every width does | — |
| a real reached through a hierarchical name | taken as integral where a pass decides whether to write a size cast | — |
| a real literal in a `case` item | compared as the evaluator compares reals; an unbased unsized item beside it is taken as one bit | — |
