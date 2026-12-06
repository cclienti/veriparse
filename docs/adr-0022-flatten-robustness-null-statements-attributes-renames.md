# ADR-0022 — Flatten robustness: null statements, attributes, header localparams, renames

- **Status**: Implemented (2026-12-05: grammar, `VerilogGenerator`,
  `ScopeTable`, `StructLowering`, `ModuleIONormalizer`, `LoopUnrolling`,
  `ModuleFlattener`, `AnnotateDeclaration`/`AnnotateScope`; tests).
- **Date**: 2026-12-05
- **Scope**: both parse modes for §2 and §5; SystemVerilog for §3 and §4.
  Every tool for the grammar and the generator; `veriflat` and `verilower`
  for the passes.
- **Normative reference**: IEEE 1800-2017 §5.12 (attributes), §6.20.4
  (local parameters), §23.6 (hierarchical names), A.1.3
  (`parameter_port_declaration`), A.6.2 (`always_construct ::= … statement`),
  A.6.4 (`statement_or_null`), checked against `docs/1800-2017.pdf`
  (2026-12-05).
- **Related**: ADR-0021 (the output check that exposed these), ADR-0006.

## 1. Problem

Flattening two real designs (a TCP and a UDP endpoint) stopped on five
defects. Each one turned out to be an instance of a wider gap, so each is
closed where the gap is rather than where it was first seen.

| Seen as | The gap behind it |
|---|---|
| `default: ;` does not parse | the null statement was accepted after `if`, `@` and `wait` only |
| an empty `begin end` under a case item prints as a bare `default:` | "no statement" is a normal tree state, and the generator printed it as nothing in most positions |
| `(* IOB = "TRUE" *) logic q;` fails with `'q' already defined` | an attribute wraps what it decorates, and the scope table did not look inside the wrapper |
| `#(parameter int A, localparam int B = A*2)` leaves `B` dangling | the header list was rebuilt from overridable parameters only |
| child port `clear` of instance `fsm` mangles `clear_done` | one collision rename used the name as an unanchored pattern, and only ports were checked for collisions at all |

## 2. Null statements

**Tree.** A statement child may be absent. This already was the case: the
shared `pickup_statements` helper replaces a dissolved empty block by
nothing, so any pass can produce it under any statement-holding node. No new
node type is introduced.

**Grammar.** `statement_or_null` (A.6.4) is accepted under a case item and
as the body of `for`, `while` and `repeat`; a lone `;` is accepted among the
statements of a block, a function and a task, where it adds nothing. In the
`statement_or_null` positions the null statement is parsed as an empty
`Block`, which means the same and is a shape every pass already handles.

**Generator.** One rule replaces the per-construct handling:

| Position | Absent statement prints as |
|---|---|
| `if`, `for`, `while`, `repeat`, `forever`, event control, case item | `;` (`statement_or_null`) |
| `always*`, `initial` | `begin end` (A.6.2 takes a `statement`, not the null statement) |

**LoopUnrolling.** A `for` or `repeat` with no body, or with an empty block,
unrolls like one over an empty block. It used to dereference the missing
body (a crash on `for (…) begin end`).

## 3. Attributes open no scope

`ScopeTable::for_each_bound_name` looks through a `Pragmalist`: the
declarations it wraps bind in the enclosing scope (§5.12). This is the one
place name binding is decided for `NameResolution`, `PackageInliner`,
`InterfaceElaboration`, `HierCallResolution` and the FSM renamer, so all of
them are corrected together. Before, an attributed declaration was unknown
to the resolver, which then declared an implicit net of the same name.

`StructLowering` registers aggregate declarations through the same wrapper;
an attributed struct variable was left unlowered.

## 4. Localparams of the parameter port list

`ModuleIONormalizer` keeps a header `localparam` (A.1.3, §6.20.4) in the
header list. `LocalparamInliner` already walks the whole module, so nothing
else changes: the value sees the instance's parameter values, and a later
parameter defaulted from it, a type localparam and a package constant all
resolve.

## 5. Names of a flattened instance

A flattened instance's declarations and block names are prefixed with the
instance name. Two rules now hold:

1. **A prefixed name the enclosing module already uses is moved aside**, to
   a fresh unique name. This applies to every declaration kind the prefix
   applies to (variables, nets, genvars, instances, functions, tasks,
   localparams) and to block names, not to ports alone. Before, parent
   `u_t` and instance `u` with an internal `t` produced two declarations of
   `u_t`.
2. **A rename matches one name exactly.** The port collision rename escapes
   the name and anchors the pattern; the replacement is taken literally
   (`$` is legal in an identifier).

Ports keep their plain prefixed name during prefixing, because the instance
connections are matched on it; `bind` settles their collisions, as before.

**Hierarchical references follow.** A path such as `u.w.s` is resolved after
flattening by joining the instance path with the name. Each flattener keeps
the names it moved (`path name → actual name`); an enclosing level re-keys
the entries of the instance it flattens, so a move made two levels down is
still found from the top. `AnnotateDeclaration` and `AnnotateScope` gain a
name adjuster hook to support this; without one they behave as before.

## 6. Consequences

- A design that held a null statement parses; its flattened text shows
  `begin end` or `;` there.
- Output names can differ from the previous release only where two
  declarations used to collide, which was invalid output.
- `AnnotateDeclaration(search, replace)` still takes a pattern; callers that
  mean a literal name must escape it, as `bind` now does.

## 7. Not covered

| Gap | Behavior | Future home |
|---|---|---|
| `for (int i = 0; …)` over a non-constant bound (not unrolled) | the header declaration is not stored, so the loop variable is undeclared in the output; rejected by `OutputCheck` (ADR-0021) | a declaration child on `ForStatement` |
| an attribute on an instance (`(* dont_touch *) ch u (…)`) | carried onto the first item the instance flattens to | drop or re-attach per item |
| a hierarchical reference into a named block of an instance (`u.blk.tmp`) | not resolved; rejected by `OutputCheck` | hierarchical resolution through block scopes |
| a non-blocking assignment directly in a task body, without `begin`/`end` | parse error | grammar |
| `assert (…) else …` action blocks | **closed by ADR-0023**: immediate assertions are parsed | — |
| two declarations of one name in the output from another cause | not detected | a duplicate rule in `OutputCheck` |

## 8. Tests

- `test_verilog` / `test_verilog_generator`: `sv_null_stmt0` (parse and
  round trip).
- `test_module_flattener`: `null_stmt0`, `attr_decl0`, `header_localparam0`,
  `rename_collision0` (ports, a `$` name, internals, a function, a block,
  and hierarchical references through two levels).
- Both endpoint designs flatten from their unmodified sources and pass their
  own testbenches flattened.
