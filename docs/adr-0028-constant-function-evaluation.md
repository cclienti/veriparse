# ADR-0028 — Which function calls are evaluated, and how far

- **Status**: Implemented (2026-12-12: `Analysis::Function`,
  `FunctionEvaluation`, `ExpressionEvaluation`, `VariableFolding`, tests).
- **Date**: 2026-12-12
- **Scope**: both parse modes; every pass that evaluates a function call
  with constant arguments.
- **Normative reference**: IEEE 1800-2017 §13.4.2 (static and automatic
  functions), §13.4.3 (constant functions), §6.21 (scope and lifetime),
  §11.3.5 (operator expression short circuiting), §11.4.7 (logical
  operators), §11.4.11 (conditional operator); IEEE 1364-2005 §10.4.5 (use
  of constant functions), §5.1.9, §5.1.13.
- **Amends**: ADR-0012 §8 (what a static function allows), ADR-0005 §3.1
  (the interpreter of a function body).

## 1. Problem

Three faults in the evaluation of a call whose arguments are constant:

1. A function that is not declared `automatic` was evaluated only when it
   had no variable other than its inputs written in its argument list. A
   static `clog2` with a loop variable, or any function that declares its
   arguments in its body, was left as a call: `localparam W = clog2(9);`
   stayed as written. Neither standard asks a constant function to be
   automatic.
2. The conditional operator evaluated both of its operands. A recursion
   that ends on it, `lg = (v <= 1) ? 0 : 1 + lg(v >> 1)`, never ended.
3. The depth of nested calls was limited to 65536, more than the stack of
   the program holds: the recursion above ended in a crash, not in an
   error.

## 2. Decision 1 — a static function is evaluated in a frame of its own

A call is evaluated with variables of its own, whatever the lifetime of
the function. For a constant function call this is what §13.4.3 says:
*"the variables are initialized as they would be for normal simulation"*
at each invocation.

A static function keeps its variables from one call to the next (§13.4.2),
so outside a constant expression a call may read what an earlier one left.
`FunctionEvaluation` does not know where the call is written; it is kept
right by two rules:

- **A variable read before it is written has no value.** The interpreter
  of the body (`VariableFolding`) already gives no value to an unwritten
  variable, and `FunctionEvaluation` folds only a body that was fully
  interpreted (ADR-0005 §3.1.1). A call whose result depends on an
  earlier one therefore reads such a variable, and is left as written.
  This also covers the result written on one branch only.
- **What the interpreter cannot see is refused from the declaration**, by
  `Analysis::Function::is_like_automatic`, for a function that is not
  automatic: a variable with an initial value (given once, at the start
  of the simulation — and illegal without the `static` keyword, §6.21).
  A variable written `static` in any function is refused as before.

Whatever its lifetime, a function with an argument that is not an input
is not evaluated (§13.4.3): the call would be replaced by a value and
what it writes back would be lost. An automatic function with a `ref`
argument was evaluated before.

### A static function that calls itself

The two calls share their variables (§13.4.2): the inner one writes over
what the outer one holds, its arguments first. A frame for each call
would compute another value, so such a call is not evaluated: it is left
as written, and a warning, given once for the function, asks for
`automatic`. A static function with no variable beside its inputs was
evaluated that way before.

Icarus Verilog and Verilator both give each call its own variables when
the call is a parameter value (`localparam A = fact(5)` is 120 with a
static `fact`), and differ outside a constant expression (`fact(x)` in an
`initial` is 1 with Icarus, 120 with Verilator). `FunctionEvaluation`
does not know which of the two it is asked for; see §5.

## 3. Decision 2 — an operand that is not needed is not evaluated

§11.3.5: `&&`, `||` and `?:` *"shall use short-circuit evaluation"*.

- **`?:`**. With a constant selector, only the operand selected is
  evaluated. The other one still gives its width and its sign to the
  result (§11.4.11, ADR-0027 §2), found without making the calls it
  holds: a call has the return type of its function, read from the
  declaration; a comparison, a logical operator or a reduction is one
  unsigned bit. When that type cannot be found this way the expression is
  not evaluated, unless the operand selected is a real value.
- **`&&`, `||`**. The second operand is not evaluated when the first one
  is false for `&&`, true for `||`.

This holds in the two places that evaluate the calls of an expression:
`ExpressionEvaluation`, and the step of `VariableFolding` that replaces
each call of a right-hand side by its value before the expression is
evaluated.

An operand that is skipped and holds no call is evaluated as before: the
change is limited to what may not end.

## 4. Decision 3 — nested calls stop before the stack does

A call evaluated inside another one runs on the stack of the program, and
takes more of it as its body nests statements and expressions. Two limits
stop a recursion, whichever comes first:

- 1024 nested calls;
- 6 MiB of stack used since the outermost call, out of a stack of 8 MiB
  on every platform (the Windows build asks for it at link time; it is
  the default elsewhere). A plain body reaches the first limit at about
  4 MiB; a body of nested blocks reaches this one sooner.

Past a limit, the call is not evaluated and an error names the function.
The calls around it make no other call: a function that calls itself from
two statements ends at once instead of trying each path.

## 5. Not covered

| Case | Behavior | Future home |
|---|---|---|
| a static function that calls itself, in a constant expression (`localparam A = fact(5);`) | not evaluated, with a warning; Icarus Verilog and Verilator evaluate it there with variables for each call | tell a constant expression from the others in `ExpressionEvaluation` |
| a static function with a variable that has an initial value, called in a constant expression | not evaluated, where §13.4.3 would allow it (the declaration is illegal without `static`, §6.21) | same |
| a recursion deeper than 1024 calls, or than 6 MiB of stack | error, the call stays as written | an interpreter that does not use the stack of the program |
| the operand `?:` does not select, when it holds a call under a concatenation, a cast, or a function whose return type has no known width | the type of the result is not known without the call: not evaluated | — |
| a function with an `output` or `inout` argument | a syntax error | parser |
| the other limits of a constant function (§13.4.3: no hierarchical reference, no system function outside those of a constant expression) | not checked: the body is evaluated when the interpreter can run it | — |

## 6. Tests

- `test_function_evaluation`: `static_function_with_variables`,
  `static_function_keeping_a_value`, `conditional_recursion`,
  `logical_recursion`, `conditional_unselected_width`,
  `conditional_unselected_one_bit`, `call_depth`.
- `test_cli_constant_functions`: the same cases through `veriflat`.
- `test_function` (analysis): `function2`, `static_function_state`.
- Checked once against Icarus Verilog: a module of twelve functions
  (static with variables, reading a variable before writing it, writing a
  part of one, recursive on `?:`), the source and its flattened output
  simulated side by side give the same values.
