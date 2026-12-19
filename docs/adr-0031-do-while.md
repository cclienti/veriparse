# ADR-0031 — The `do … while` loop

- **Status**: Accepted (2026-12-19). Implemented.
- **Date**: 2026-12-19
- **Scope**: SystemVerilog only; every tool that parses (`veriflat`,
  `veriobf`, `verilower`). IEEE 1364-2005 has no `do … while`, and `do` is
  not one of its keywords.
- **Normative reference**: IEEE 1800-2017 §12.7.5 (the `do … while` loop),
  §12.8 (jump statements), A.6.8 (`loop_statement`). Checked against
  `docs/1800-2017.pdf` (2026-12-19).
- **Amends**: ADR-0014 §7.3 and §15 (the `do…while` row), ADR-0022 §7 (the
  `do … while` parse error).

## 1. Problem

`do statement_or_null while ( expression ) ;` (A.6.8) is a parse error. The
loop "tests its control expression at the end of the loop" (§12.7.5): the
body runs at least once.

In a process that `verilower` lowers, it is the natural spelling of a
handshake wait that must pass at least one edge before it tests its
condition:

```systemverilog
do @(posedge clk); while (!beat);                   // one state
```

The spellings that parse today either cost a second state
(`@(posedge clk); while (!beat) @(posedge clk);`, merged only under
`--fsm-merge`) or turn the test around
(`forever begin @(posedge clk); if (beat) break; end`).

## 2. Decision 1 — a node of its own

`DoWhileStatement { statement, cond }`, the children in source order. It does
not inherit `WhileStatement`: node types are tested exactly, and a pass that
handles a `while` would read a `do … while` as one and test the condition
before the first run. A pass that does not know the new node reaches it
through its default case: a walk visits its children, and the `verilower`
walk refuses it by its generic message.

The keyword is a SystemVerilog one: in Verilog mode `do` stays an
identifier, as `break` and `continue` do.

## 3. Decision 2 — what each pass does with it

| Pass | Behaviour |
|---|---|
| parser | `TK_DO statement_or_null TK_WHILE ( expression ) ;`, in a block as in a subroutine body |
| `VerilogGenerator` | prints `do <statement> while(<cond>);`, the test on the `end` line of a block, on a line of its own after a single statement, and the null body as `do; while(…);` |
| `VariableFolding` (and the constant function interpreter) | runs the body, then tests the condition, then repeats; `continue` goes to the test (§12.8: "executes the loop control"), `break` leaves the loop. A loop it can run to its end is replaced by its iterations, as a `while` is |
| `ConstantFolding` | the condition is self-determined (§11.6.1), as the one of a `while` |
| `LoopUnrolling` and the jump helpers | a loop that owns its `break` and `continue` (`is_loop_statement`): a loop around it that owns no jump still unrolls. `LoopUnrolling` does not unroll it, as it does not a `while` |
| `DeadcodeElimination` | kept with a null body: `do ; while (c);` is not a no-op, unlike the empty `while` the pass removes |
| `FsmLoopLowering` | rotates it (§4) |

## 4. Decision 3 — `verilower` rotates it into a `forever`

Before the walk, `FsmLoopLowering` rewrites

```systemverilog
do S while (c);
```

into

```systemverilog
forever begin S' if (c) continue; else break; end
```

where `S'` is `S` with each `continue` the loop owns — not one of an inner
loop — replaced by `if (c) continue; else break;`. That is §12.8 exactly:
`continue` "jumps to the end of the loop and executes the loop control", and
the loop control of a `do … while` is its test. A `break` in `S` leaves the
`forever`, which is leaving the `do … while`.

The test sits in the `if`, not in an `if (!c) break;`: a condition that is X
takes the `else` and leaves the loop, as the source does (§12.4: an X
condition is false), where `!c` would also be X and stay in the loop.

The rotation adds no state: the segment that ends at the body's last wait
tests `c` and goes back to the body's first state or on, which is the
§7.3 back-edge of a `while`. The `forever` is only that back-edge (ADR-0014
§2), so the rules of a `forever` apply: a body with no cut point is refused
as a zero-delay loop (§9.2.2.1).

A `veriparse_no_unroll` on a `do … while` stays on the `forever`, where it
has no effect: the loop is not bounded and is never unrolled.

## 5. Not covered

| Construct | Behaviour | Home |
|---|---|---|
| `foreach` (A.6.8) | parse error, as before | its own decision, with the arrays it walks |
| a `do … while` with no cut point in a marked process | refused as a zero-delay loop, as a `while` is | — |
