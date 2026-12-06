# ADR-0023 — Immediate assertions

- **Status**: Implemented (2026-12-05: `ImmediateAssert` / `ImmediateAssume` /
  `ImmediateCover` nodes, grammar, generator, tests).
- **Date**: 2026-12-05
- **Scope**: the SystemVerilog parse mode. In Verilog-1364 `assert`,
  `assume`, `cover` and `final` stay ordinary identifiers.
- **Normative reference**: IEEE 1800-2017 §16.3 (immediate assertions),
  §16.4 (deferred assertions), A.6.10 (assertion statements), A.6.3
  (`action_block`), checked against `docs/1800-2017.pdf` (2026-12-05).
- **Amends**: ADR-0007 §"future nodes" (assertions were listed as not
  parsed).

## 1. Problem

No assertion statement was parsed. The elaboration-check idiom

```systemverilog
initial begin
   assert (STRIDE_W <= AW)
     else $fatal(1, "STRIDE_W must be <= DEPTH + 3");
end
```

was a syntax error, so a design holding one could not be read by any tool.

## 2. Decision 1 — a node per assertion kind

```yaml
ImmediateAssertion:           # base, never built by the parser
  properties:
    deferral: enum(NONE, OBSERVED, FINAL)
  children:
    cond: Node
    pass_statement: Node
    fail_statement: Node
ImmediateAssert: {inherit: ImmediateAssertion}
ImmediateAssume: {inherit: ImmediateAssertion}
ImmediateCover:  {inherit: ImmediateAssertion}
```

One node per keyword (ADR-0001: a node per form, no kind enum). `deferral`
is a property because it does not change the node's shape: `assert (c)` is
`NONE`, `assert #0 (c)` is `OBSERVED`, `assert final (c)` is `FINAL` (§16.4).

The action block (A.6.3) is `statement_or_null`, or an optional pass
statement followed by `else statement_or_null`. Its two halves are the
`pass_statement` and `fail_statement` children. A null pass statement is
held as no statement. A null fail statement is held as an empty block:
`assert (c) else;` silences the failure, where `assert (c);` makes the tool
report it (§16.3), so the two must not read back the same. The passes that
drop an empty statement keep this one (`pickup_statements`,
`DeadcodeElimination`), and it is written `else begin end`.
A cover takes no `else` (A.6.10) and the parser rejects one.

## 3. Decision 2 — an `else` binds to the closest assertion or `if`

`if (a) assert (b) else s;` gives the `else` to the assertion, as the
`if`/`else` rule does. The generator keeps that reading stable: when an
assertion has a fail statement and its pass statement is itself an `if` or
an assertion, the pass statement is printed inside `begin`/`end`.

## 4. Decision 3 — the passes carry assertions through unchanged

An immediate assertion is a statement whose children are an expression and
two statements. The passes treat it like any other statement: parameters
and localparams are inlined in its condition, names are prefixed when an
instance is flattened, and the statement is written to the output.

The condition is folded like any expression, so an elaboration check on
parameters comes out as `assert (1'b1) else $fatal(…)`, or `1'b0` when it
does not hold. The statement itself is never removed or acted on: it stays
in the output and the downstream tool runs it. Failing the flatten on a
false constant condition is a possible later addition.

Synthesis tools ignore immediate assertions, so `SynthesizableCheck` does
not reject them.

An assertion is accepted wherever a statement is: in a procedure, in a
block, and as a statement of a function or task body (A.2.6, A.2.7). The
grammar keeps a separate statement list for subroutine bodies, so the rule
is listed there too.

## 5. Not covered

| Feature | Behavior | Future home |
|---|---|---|
| concurrent assertions (`assert property (…)`, `cover property`, sequences, properties, §16.5 onward) | parse error | own ADR |
| a deferred assertion as a module item, outside a procedure (`deferred_immediate_assertion_item`, A.6.10) | parse error | grammar |
| a statement label (`chk: assert (…)`, A.6.4) | parse error: no statement takes a label | grammar, for every statement |
| `final` blocks | parse error; `final` is a keyword in SystemVerilog mode | grammar |
| a constant-false elaboration check failing the flatten | kept in the output | `veriflat` option |

## 6. Tests

- `test_verilog` / `test_verilog_generator`: `sv_assert0` (the three
  keywords, simple and deferred, every action-block shape, `else` binding;
  parse and round trip); `sv_assert_subroutine0` (an assertion as the whole
  body of a function and of a task).
- `test_module_flattener`: `assert0` (an elaboration check on parameters of
  a flattened instance, and an assertion on signals); `assert_empty_else`
  (an empty `else` survives flattening).
