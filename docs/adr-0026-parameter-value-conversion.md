# ADR-0026 — The value a parameter holds

- **Status**: Implemented (2026-12-06: `ParamValue`, `ParameterInliner`,
  `LocalparamInliner`, `ConstantSelectNaming`, `ExpressionEvaluation`,
  Verilog generator, tests).
- **Date**: 2026-12-06
- **Scope**: both parse modes; every tool that inlines parameters
  (`veriflat`, `verilower`, `veriobf`).
- **Normative reference**: IEEE 1800-2017 §6.20.2 (value parameters),
  §23.10 (overriding module parameters: the four conversion rules),
  §6.24.1 (cast operator), §5.7.1 (integer literal constants), §11.4.12
  (concatenation), Table 11-2 (operator precedence), A.8.4 (`primary`);
  IEEE 1364-2005 A.8.4. Checked against `docs/1800-2017.pdf` and
  IEEE 1364-2005 (2026-12-06).
- **Extends**: ADR-0019 §"parameters" (the same rule, there for unbased
  unsized literals only). **Amends**: ADR-0020 §5 (the `$bits` of a typed
  parameter row is closed).

## 1. Problem

A parameter declared with a type or a range holds its value *converted to
that type* (§6.20.2, §23.10). The inliners substituted the expression as written
instead, so the value arrived in every place the parameter is read with its
own width and sign:

```systemverilog
parameter logic [2:0]  P = 5;       // {P, a}  → { 5, a }         32 bits, illegal in a concatenation
parameter logic [2:0]  P = 3'd7+3'd1;//  P      → 4'd8            should be 3'd0
parameter signed [3:0] S = 4'd9;    // S < 0   → 1'b0             S is -7
parameter bit [1:0]    B = 7;       // {B, x}  → { 7, x }         B is 2'd3
localparam logic [4:0] L = P + 1;   // $bits(L)→ $bits(6)         32, should be 5
```

Every result above was written out without a message.

Two neighbours of the same substitution were wrong too:

- a parameter kept symbolic (`-p '{W:}'`) still had its *default* spread
  into the parameters that read it: `parameter B = W*2` came out as `16`
  whatever `W` is later given;
- a select on an inlined constant with a variable index was printed as
  `8'ha5[i]`, which is not legal text.

## 2. Decision 1 — convert the value where it is known

`ParamValue::convert` gives a parameter's value the type of the parameter.
`ParameterInliner` and `LocalparamInliner` call it on each parameter just
before its value is spread into the others and the body. Parameters are
declared before they are read, so at that point every parameter the value
reads has been substituted (and converted) already.

| Declaration | Value given | Value held |
|---|---|---|
| a type or a range of constant width `W` | folds to a number | the `W`-bit constant: the low bits, two's complement when the type is signed. The base the number was written in is kept. |
| `int`, `integer` | folds to an unsized number that fits | the plain number: an unsized decimal is already a 32-bit signed value (§5.7.1) |
| a signing alone (`parameter signed P`) | a sized number | the same width, signed |
| none | anything | as written: the value's own type is the parameter's (§6.20.2) |
| `real`, `string`, a struct, an unpacked array | anything | as written |

A concatenation or a replication of sized constants folds here to one
constant of the summed width (§11.4.12), so `{8'h11, 8'h01}` is held as
`16'h1101`.

**A value that does not fold yet** reads a kept parameter or calls a
function evaluated later. It is cast to the type: `W'(expr)`, inside
`signed'( )` or `unsigned'( )` (§6.24.1: a size cast keeps the sign of its
operand, so the sign of the type is always stated). `ExpressionEvaluation`
now folds a size cast and a signing cast of a constant, so the cast
disappears as soon as its operand is known. The folded size cast keeps the
operand's sign; an unsized decimal number is signed (§5.7.1), so `8'(5)`
folds to `8'sd5`.

A cast is SystemVerilog. It is written only when the parameter's type is
itself a SystemVerilog keyword (`logic`, `bit`, `byte`, `shortint`, `int`,
`longint`), so a Verilog-1364 source never receives one. Otherwise the
value is inlined as written and a warning names the parameter.

Two cases keep the value as written without a warning: an `int`/`integer`
parameter whose value does not fold (it is almost always an `int`
expression already, such as a function returning `int`), and a literal
that does not fold (`x`/`z` digits, a string, a real).

## 3. Decision 2 — a kept parameter stays a name

A parameter listed without a value is kept as a parameter of the output
module. It is no longer spread into the other parameters: `B = W*2` is
inlined as `W*2`, and a port `[B-1:0]` comes out as `[W*2-1:0]`. Its own
declaration is left untouched.

A parameter whose value or range reads a kept parameter, and whose type
takes no cast (a range alone, `integer`, `reg`), cannot be given its type
here. It stays declared, and the declaration does the conversion. Only a
kept parameter has this effect: a genvar or a parameter inlined later is
still inlined (§6), since the pass that gives it its value needs that.

```
module top #(parameter W = 8,                 module top #(parameter W = 8) (…);
             parameter [W-1:0] R = 3) (…);  →   localparam [W-1:0] R = 3;
  assign y = {R, 1'b1};                         assign y = { R, 1'b1 };
```

It is a `localparam` from then on, since it has its value, and one of the
parameter port list moves first among the module items (a list holds no
localparam in IEEE 1364-2005). The parameters that read it keep its name.
`LocalparamInliner` applies the same rule and leaves it declared.

## 4. Decision 3 — a constant read by a select keeps a name

A parameter read with a constant index folds to the bits selected. Read
with a signal (`K[i]`, `C[j*4 +: 2]`), the inlined value left a select on a
constant. IEEE 1364-2005 has no form for it. IEEE 1800-2017 allows one, on
a concatenation (A.8.4: `concatenation [ [ range_expression ] ]`), so
`{ 8'ha5 }[i]` is legal there, but the tools do not agree on it:

| Tool | `{ 8'ha5 }[i]` |
|---|---|
| Verilator 5 | accepted |
| Icarus Verilog, `-g2012` | syntax error |
| Yosys, `read_verilog -sv` | syntax error |

The output therefore keeps away from the form (`CLAUDE.md`, "Specs &
ADRs": the convention the tools share wins). `ConstantSelectNaming` runs at
the end of `ResolveModule`, once everything that folds has folded. A select
still applied to a constant (a literal, or a concatenation or replication
of literals) reads a `localparam` declared for that constant, first among
the module items:

```
localparam logic [7:0] K = 8'hA5;        localparam K = 8'ha5;
assign y = K[i];                    →    assign y = K[i];
assign z = K[3];                         assign z = 1'b0;
```

- The localparam is declared without a type: it has the width and the sign
  of its value (§6.20.2), which Decision 1 already converted.
- It takes the name of the parameter the constant is the value of, when
  that name is still free; the inliners report what they replaced. Any
  other constant gets a generated one (`select_constant`, made unique).
- One constant read by several selects is declared once.

The generator still writes a select on any other operand as a
concatenation of itself, for a tree that did not go through
`ResolveModule`.

## 5. Decision 4 — a conditional operand keeps its parentheses

Found while testing §2, and older than every release checked (v2.2.2). The
generator removes the parentheses of an operand that binds tighter than the
operator around it. The conditional operator had no precedence entry and
was taken for a primary:

```
a * (c ? x : y)   →   a * (c) ? x : y        // (a * c) ? x : y
```

It now has the lowest precedence (Table 11-2), below `||`.

## 6. Not covered

| Case | Behavior | Future home |
|---|---|---|
| a parameter that stays declared (§3) and is read by a generate condition, a loop bound or a range | not folded there: the name stays, and the pass that needs the value fails | — (needs the kept parameter's value) |
| a parameter that stays declared (§3), declared in the parameter port list and read by a port | declared after the port that reads it | keep it in the list in SystemVerilog |
| a select written on a concatenation in the source (`{a, b}[i]`, 1800-2017 A.8.4) | parse error, as before | grammar |
| a parameter with a range alone whose value reads a genvar, or a localparam inlined after it (`parameter [3:0] P = AW - 1`, `AW` a body localparam) | inlined as written, with a warning: the later pass that gives the name its value needs the parameter inlined | one inliner for parameters and localparams, in declaration order |
| a typed parameter whose value is a literal that does not fold (`x`/`z` digits, a string, a real) | inlined as written, with its own width | cast it, or keep it declared |
| a parameter with a range alone whose value is a function call the inliner cannot fold | inlined as written, with a warning | evaluate the function at inlining |
| an untyped parameter whose value is an expression (`parameter P = 3'd7 + 3'd1`) | inlined as the expression; its width then follows the context it lands in | fold it self-determined |
| the width `ConstantFolding` gives a folded expression (`3'd7 + 3'd1` → `4'd8`, `S >>> 1` narrower than `S`) | unchanged: wrong inside a concatenation or another self-determined context | width rules of §11.6 in `ExpressionEvaluation` |
| a concatenation of constants outside a parameter value | not folded | `ExpressionEvaluation` |

## 7. Tests

- `test_param_value`: `width_in_concat`, `truncation_and_sign`,
  `override_and_dependent_localparam`, `int_and_untyped_stay_plain`,
  `concat_value_and_select` (a select with a signal reads a localparam of
  the parameter's name), `function_value`, `kept_parameter`,
  `kept_parameter_range` (a range that reads a kept parameter),
  `later_names_are_inlined` (a genvar, a localparam inlined later),
  `size_cast_keeps_sign`.
- `test_parameter_inliner`: `parameter0_overload0` (updated reference:
  `RESET_VALUE`, whose range reads the kept `WIDTH`, stays a localparam).
- `test_unbased_unsized`: `dependent_range` (a localparam that reads a
  narrower one now has its own width).
- `test_verilog` / `test_verilog_generator`: `cond_operand0` (a conditional
  as the operand of a binary operator, parse and round trip).
- Updated references: `parameter0`, `parameter1` (a `-1` held by a 32-bit
  range), `struct_pattern0`, `struct_pattern1`, `struct_pattern_init0`,
  `header_localparam0` (a cast of a constant now folds).
