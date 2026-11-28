# ADR-0006 — Broad name-resolution pass (`NameResolution`)

- **Status**: Accepted — **implemented** (all §7 phases; the §8 items stay
  deferred with their named future homes). Amended 2026-11-26: §9, IEEE
  1800-2017 §6.10 implicit nets.
- **Date**: 2026-07-04 (amended 2026-11-26)
- **Scope**: The symbol-aware pass that resolves the parser deferrals catalogued in
  [ADR-0003](adr-0003-parser-ambiguity-deferred-resolution.md) by generalizing the
  `ScopeTable` seam of [ADR-0004 §6](adr-0004-package-import-resolution.md):
  `Call → {FunctionCall, TaskCall}` (with the ADR-0003 §6 statement-call grammar
  fix), `Instance → InterfaceInstance`, `NamedType → InterfaceType`,
  `TypeCast{NamedType} → SizeCast`, `TypeOpExpr → TypeOpType`, plus the §25.5
  modport-placement check deferred by [ADR-0002 §5.1](adr-0002-systemverilog-interfaces.md).
- **Normative reference** — same as ADR-0001, per parse mode:
  - SystemVerilog mode → **IEEE 1800-2017** (`docs/1800-2017.pdf`);
  - Verilog mode → **IEEE 1364-2005** (`docs/verilog-std-1364-2005.pdf`).
  Clauses that drive decisions here: **§13.4.1** (functions callable as
  statements), **§23.2.2.3** (port direction defaulting/inheritance), **§25.3–25.5,
  §25.9** (interfaces/modports), **§26.4–26.6** (import visibility — already
  resolved upstream by `PackageInliner`).
- **Relationship to prior ADRs**:
  - **ADR-0003** is the input contract: its §7 table lists what stays unresolved
    after parsing. This pass resolves rows 3.1–3.4 and 4.4; it does **not** touch
    rows 4.1/4.2 (implicit type/net defaults — see §8) or 4.3/4.5 (the `::` axis —
    already consumed by `PackageInliner`).
  - **ADR-0004 §6** promised the `ScopeTable` generalization implemented here:
    "asks the binding's *kind* rather than copying it".
  - **ADR-0002 §5** specifies the interface-resolution duties (instance re-tag,
    bare-port promotion); §5.1 defers the modport-placement check to this pass;
    §3.1 defers the directed-port-that-is-an-interface rewrite to this pass.
  - **Implementation order**: step 4 of the SV-support roadmap — see
    [ADR-0001 §11](adr-0001-type-declaration-split.md). Both prerequisites
    (steps 2 and 3) are done.

---

## 1. Principle

> The parser recorded, honestly, what syntax could not decide (ADR-0003 §1). This
> pass owns the *other half* of that contract: one symbol-aware sweep that asks,
> for each deferred node, **what does this name declare?** — and re-tags the node
> to its precise form. It never guesses: a name it cannot classify leaves the
> neutral node in place (with a diagnostic), exactly as conservative as the parser
> that emitted it.

Two structural choices follow:

1. **One pass, one walk.** All the deferrals need the same two ingredients — a
   *design-level* index (module vs interface definitions) and a *lexical* scope
   stack (what a name binds to here). Building them once and applying every
   re-tag in a single sweep avoids N passes × N walks and keeps the resolution
   order self-consistent.
2. **Run after `PackageInliner`.** Downstream of step 2 every module/interface is
   self-contained: imports are materialized as local declarations and `::` scopes
   are gone. `NameResolution` therefore needs **no package logic at all** — only
   locals and design-level definitions. (Run standalone on un-inlined input it
   still works; imported names simply stay unresolved-with-diagnostic.)

---

## 2. `SymbolKind` — the classifier the seam was waiting for

`ScopeTable::Binding` (scope_table.hpp) gains a **kind**:

```cpp
enum class SymbolKind {
    UNKNOWN,    // not a symbol-declaring node — callers treat as unbound
    VALUE,      // Var, Net, Param (value), Arg, Genvar, EnumItem — a name with a value
    TYPE,       // Typedef, TypeParam — a name that denotes a data type
    FUNCTION,   // Function declaration
    TASK,       // Task declaration
    MODULE,     // design-level Module definition
    INTERFACE,  // design-level Interface definition
};
```

Classification is **syntactic on the declaration node** (`node_kind(decl)`): the
declaration's node type fully determines the kind — no inference, no
type-checking. `EnumItem` names count as `VALUE` (they are constants in scope,
§6.19). The existing `Binding` fields (`decl`, `package`, `origin`,
`defining_package`) are unchanged; `PackageInliner` keeps compiling with kind
recorded but unused (it copies declarations; it never needed the kind).

---

## 3. The two tables

### 3.1 Design index (global, one per run)

A `map<string, DesignEntry{kind: MODULE|INTERFACE, node}>` built from every
`Description.definitions` across all sources — the same shape as the existing
`Analysis::Module::get_module_dictionary()`, extended to interfaces. Names are
global (§3.13); a duplicate definition name is a hard error.

### 3.2 Lexical scope stack (innermost-out lookup)

A stack of `ScopeTable`s pushed/popped during the walk. Scopes and what they
contribute:

| Scope | Contributes |
|---|---|
| Module / Interface body | ports (their inner decl names), params, body `Declaration`s, `Function`/`Task` names, `Genvar`s, `EnumItem`s of anonymous enums — those inside a `generate … endgenerate` region included, since a region is no scope (§27.3) |
| Function / Task | args (`Arg`), return name (the function's own name, legacy form), local decls |
| Named / unnamed `Block`, generate blocks | local decls, genvars |

Lookup is nearest-scope-first. The table for a scope is built from **all** its
items before its bodies are walked — which deliberately does **not** diagnose
the §6.18 type-before-use ordering rule (a user-defined type must be defined
before it is used — the same reading ADR-0004 §3 applies to packages). An
out-of-order typedef reference therefore *resolves* here; flagging it is a
validation concern for the future checker family (§8), not a resolution
concern.

---

## 4. Resolutions performed (the ADR-0003 rows, made concrete)

### 4.1 Statement calls — grammar emits neutral `Call`; pass re-tags (ADR-0003 §3.1 + §6)

**Grammar change (part of this step):** the statement-position `task_call` rule
(`verilog_parser.yy:5585`, used at `:5756`) stops fabricating `TaskCall` and
builds the **neutral `Call`** the schema always intended — in **all six**
productions (bare `t;`, `t();`, `t(args);`, and their three
`package_scope`-prefixed forms), not just the unscoped ones. Expression position keeps emitting
`FunctionCall` (a task cannot be an operand — still decisive).

**Pass re-tag** for a statement `Call` — skipped if `hier` **or `scope`** is
set. `hier`: hierarchical calls are not modelled (ADR-0001 §3.3.1). `scope`: a
`pkg::t();` only reaches this pass un-inlined (standalone run, §1); looking up
its *bare* name in the lexical stack could bind an unrelated local and re-tag
the call against the wrong symbol — so scoped calls are left neutral, exactly
like every other name this pass cannot own:

| `name` binds to | Result |
|---|---|
| `TASK` | `TaskCall` |
| `FUNCTION` | `FunctionCall` (legal as a statement, §13.4.1 — plus a warning diagnostic, as the standard suggests when the value is discarded) |
| anything else / unbound | left as neutral `Call` + warning (never a guess) |

**Ripple:** conservative call handling must match the **`Call` base category**
(`is_node_category(NodeType::Call)`) so it covers `Call`/`TaskCall`/
`FunctionCall` uniformly — and most of it **already does**: `VariableFolding`
(give-up trigger + never-fold-a-task-actual, ADR-0005 §3.1.1),
`ModuleObfuscator` and `AnnotateDeclaration` all match the category today;
`DeadcodeElimination` has no call-specific matching at all (it tracks uses via
the `Identifier` category, which `Call` inherits). The remaining true ripple is
**`Analysis::Module::get_taskcall_nodes` / `get_taskcall_names`**
(`module.cpp:238–250`): they exact-match `NodeType::TaskCall` and would return
empty for every statement call after the grammar change — re-point them at the
`Call` category (and audit their callers and `test_taskcall`). Note the
re-pointed API (`get_call_nodes`/`get_call_names`) is **wider** than the old
one: it also returns expression-position `FunctionCall`s, because after
re-tagging, statement-vs-expression position is no longer recoverable from the
node type alone — the widening is documented on the API. Golden churn:
every parser/pass golden holding a statement-position `TaskCall` regenerates to
`Call` — mechanical, expected (rendering is identical, so no `.v` output
changes).

### 4.2 Interface re-tags (ADR-0002 §5, §3.1)

**Precedence rule:** the lexical scope stack is consulted **first**; only a
name the stack does not bind is checked against the design index. A local
`typedef X` legally shadows a design-level `interface X` for a type reference,
so "is `X` an interface?" is never asked before "what does `X` bind to here?".
(The design index is not a lexical binding — it is the fallback namespace of
design elements.)

- `Instance`/`Instancelist` whose `module` names an `INTERFACE` →
  **`InterfaceInstance`** (pure tag; fields cloned as-is; rendering identical).
  **Ripple — exact-type matchers must not miss the subclass:**
  `AnnotateDeclaration` (`annotate_declaration.cpp:73,148`) and
  `UniqueDeclaration` (`unique_declaration.cpp:53`) test
  `is_node_type(Instance)`, and `Analysis::Module::get_instance_nodes`
  (`module.cpp:435`) exact-matches — all three must match the `Instance`
  **category** (or explicitly include `InterfaceInstance`), else a flattened /
  obfuscated module skips renaming an interface instance's declaration while
  its references are renamed. Note the tag is a stepping stone: interface
  *elaboration* (§8) will eventually replace the instance by its individual
  fields — this pass only guarantees the instance is *identifiable*.
- Port `decl: Arg{ type: NamedType{X} }` (the deferred bare form) where `X`
  resolves to an `INTERFACE` → `Arg.type` becomes **`InterfaceType{X}`** (no
  modport, not virtual — those were decisive at parse time, ADR-0002 §4). Only
  the type child changes; the `Port` wrapper, `Arg` name and any
  `unpacked_dims` (an interface **array** port, `my_if p [3:0]`) survive
  untouched. `packed_dims` on that `NamedType` → hard error (an interface type
  takes no packed dims).
- Directed port `decl: ImplicitNet{ type: NamedType{X} }` where `X` resolves to
  an `INTERFACE` (the ADR-0002 §3.1 inherited-direction case) → rewritten to
  the interface-port form
  `Port{ direction NONE, decl: Arg{ type: InterfaceType{X} } }`, carrying the
  name and `unpacked_dims` onto the `Arg` — the §23.2.2.3 inheritance applied
  to what turned out to be an interface port is undone, since an interface port
  admits no direction (A.1.3: `interface_port_header` has no `port_direction`).
- `Var{ type: NamedType{X} }` / `Typedef` target / `Arg` in tf where `X`
  resolves to an `INTERFACE` → **hard error**: an interface as a data type
  requires `virtual` (§25.9); a non-virtual interface variable is not a
  declaration but an instantiation, which the grammar already parses separately.
- Bare port `Port{ decl: Arg{ type: NamedType{X} } }` where `X` binds to a
  `TYPE` (typedef) — the other side of the ambiguity: the port is a **typed net
  port** whose omitted direction §23.2.2.3 resolves by default/inheritance —
  which this pass, like the parser, does **not** fabricate (future
  default-resolution pass, cf. §8). Rewritten to
  `Port{ direction NONE, decl: ImplicitNet{ type: NamedType{X} } }` — the
  `Port` wrapper, name and `unpacked_dims` survive — plus a diagnostic noting
  the still-unresolved direction default.

### 4.3 Modport placement check (ADR-0002 §5.1)

A `Modport` whose enclosing definition is not an `Interface` → **hard error**
(§25.5). Pure validation; no rewrite.

### 4.4 Cast disambiguation (ADR-0003 §3.2)

`TypeCast{ target: NamedType{N}, expr }` with unscoped, undimensioned `N`:

| `N` binds to | Result |
|---|---|
| `VALUE` (param/localparam/genvar/enum item) | **`SizeCast{ size: Identifier{N}, expr }`** |
| `TYPE` | stays `TypeCast` (now known-correct) |
| unbound | left + warning |

### 4.5 `type()` operand (ADR-0003 §3.3)

`TypeOpExpr{ expr: <bare Identifier N> }`: `N` binds to `TYPE` →
**`TypeOpType{ type: NamedType{N} }`**; binds to `VALUE` → stays `TypeOpExpr`
(known-correct); unbound → left + warning. Any non-bare-identifier operand is
untouched (already an expression).

---

## 5. Pass placement & structure

- **Class**: `Passes::Transformations::NameResolution : TransformationBase`,
  files `name_resolution.{hpp,cpp}` beside `package_inliner.*`. Entry:
  `run_design(const std::vector<AST::Node::Ptr> &sources)` (builds the design
  index across sources, then walks each) — mirroring
  `PackageInliner::run_units`; the single-node `process()` resolves against
  whatever index one source provides.
- **veriflat pipeline** (main.cpp): `PackageInliner::run_units` →
  **`NameResolution::run_design`** → module dictionary → `ModuleFlattener` → … .
  Re-tagging before flattening keeps the flattener consuming precise nodes (and
  is where a future interface *elaboration* would slot).
- **`ScopeTable`**: already lives in its own translation unit
  (`scope_table.{hpp,cpp}`); it gains `SymbolKind kind` on `Binding` and a
  `classify(decl)` helper. `PackageInliner` behaviour unchanged (the kind is
  recorded, unused there).

---

## 6. Error / diagnostic policy

The pass distinguishes **illegal** from **unresolvable**:

- *Illegal* (standard violation, certain): interface used as a non-virtual data
  type; packed dims on an interface port type; modport outside an interface;
  duplicate design-level name → **hard error** (pass returns non-zero).
- *Unresolvable* (name unbound — e.g. running without `PackageInliner`, or a
  black-box reference): **leave the neutral node, emit a warning**. Neutral nodes
  are already handled conservatively downstream (ADR-0005 §3.1.1 gives up on
  them), so an unresolved name degrades gracefully, never silently wrongly.

---

## 7. Phasing (each lands green)

1. **`ScopeTable` generalization** — `SymbolKind` on `Binding` + `classify()`;
   `PackageInliner` untouched behaviourally. Unit tests on the table itself.
2. **Statement-call neutralization** — grammar emits `Call` (all five
   productions); the `Analysis::Module` taskcall helpers re-pointed at the
   `Call` category (most passes already match it, §4.1); goldens regenerate
   (TaskCall → Call in yamls, `.v` output identical).
3. **`NameResolution` core** — design index + scope stack + `Call` re-tagging
   (§4.1). Pass unit tests (testcases + refs, per lib/test/passes conventions).
4. **Interface re-tags + modport check** (§4.2/§4.3). Resolves the two ADR-0003
   entries added by ADR-0002.
5. **Cast / type() disambiguation** (§4.4/§4.5).
6. **veriflat integration** — pipeline slot + an end-to-end cosim case with an
   interface-using design (as far as flattening supports it today).

ADR-0003's §7 table statuses flip to "resolved by `NameResolution`" as each
phase lands, and the ADR-0001 §11 step-4 row is re-pointed at this ADR when it
is accepted.

---

## 8. Out of scope (kept deferred, with their future homes)

- **Implicit defaults** (ADR-0003 §4.1/§4.2: `ImplicitType`→`logic`,
  `ImplicitNet`→`` `default_nettype ``, §23.2.2.3 first-port `inout`) —
  **implemented by ADR-0012** (`DefaultResolution`): context-local, no symbol
  table, run design-wide after this pass; the parse-only tools do not run it,
  preserving round-trip fidelity.
- **Effective subroutine lifetime** (§13.3.1/§13.4.2) — **implemented by
  ADR-0012 §8** (2026-07-30): a `Function`/`Task` with `lifetime: NONE`
  now takes the enclosing `module`/`interface`/`package` default (itself
  `NONE` ⇒ **static**), made explicit on every subroutine so
  `FunctionEvaluation`/`ModuleFlattener` check `AUTOMATIC` instead of
  assuming it. The two parser gaps this needed are closed with it: the
  module header lifetime (A.1.2 `module_keyword [ lifetime ]
  module_identifier`, which `package`/`interface` already parsed) and the
  `static` spelling of a subroutine lifetime (A.2.6 `lifetime ::= static |
  automatic`) — the latter being how one overrides an `automatic`
  enclosing scope.
- **Hierarchical (`.`) resolution** (`hier` axis, `u1.t()` calls, `disable`
  targets). Partially exists today, and stays where it is:
  `ModuleFlattener::replace_scoped_identifiers` resolves **downward
  instance-path references at flatten time** — it matches an identifier's
  `hier` label list against the instance tree built while inlining and rewrites
  `u1.u2.sig` to the flattened prefixed name (`u1_u2_sig`); a path into a kept
  (not-flattened) instance fails the match and correctly stays hierarchical in
  the output. That mechanism is inherently coupled to the instance tree, which
  only exists **during** flattening — so it cannot move into this pass, which
  runs before the flattener on the still-folded hierarchy. `NameResolution`
  leaves `hier`-carrying nodes untouched (cf. §4.1: a call with `hier` set is
  skipped). Known gaps of the flatten-time mechanism, recorded here as
  deferrals, not silent behavior: the leaf signal name is appended without
  existence-checking; matching is top-relative only (a hierarchical ref
  written *inside* a child module, and upward/`$root` references, are
  unsupported). Fixing those is `ModuleFlattener` work, out of scope here.
  (The third gap once listed here — name-only label matching that ignored a
  `HierLabel` index — was closed by ADR-0008: `match_scope` folds a constant
  index into the label key, so `u[2].sig` resolves into split instance
  arrays.)
- **Interface elaboration** (flattening a design *through* an interface) —
  **implemented by ADR-0008** (`InterfaceElaboration`, invoked from
  `ModuleFlattener`), consuming exactly the tags this pass produces. The
  implemented shape differs from the field-by-field replacement sketched when
  this item was deferred: each interface definition transplants into a
  **pseudo-module** that elaborates through the existing per-instance clone →
  parametrize → inline path (which is what binds per-instance parameter values
  — the reason this pass tags `InterfaceInstance` and preserves its
  `parameterlist` untouched), and every `port.field` access rewrites onto the
  connected instance's flattened signals by hier-label aliasing.
- **Expression-position `FunctionCall` validation** (name actually a function?)
  — diagnostics-only concern for a later validation pass (ADR-0005 §3.6 family).

## 9. Amendment (2026-11-26) — implicit nets (IEEE 1800-2017 §6.10)

**Problem.** An identifier used in an instance's port connection list, or
on the left-hand side of a continuous assignment, and declared nowhere, is
an implicit scalar net of the default net type (§6.10). Nothing created
it: `ModuleFlattener` failed on `sub u0(.y(mid))` with *Identifier 'mid'
not declared*, on code iverilog and Verilator accept (Verilator with an
`IMPLICIT` warning under `-Wall`). Telling such a name from a declared one
is symbol work, which ADR-0012 keeps out of `DefaultResolution`; this pass
has the scope stack.

**Rule, verified against `docs/1800-2017.pdf` §6.10.** In those two
positions an identifier not declared in the scope or in any scope it can
reference directly gets an implicit scalar net, belonging "to the scope in
which the net reference appears". The clause covers an identifier *used in*
the connection list, so a name inside a connection expression
(`.a({m0, b})`) counts as much as a bare one; on a left-hand side only the
assigned names count — the name, a concatenation's members, the base of a
select, never an index. §23.3.2.3 forbids the `.name` and `.*` forms from
declaring one; neither is parsed. Only Verilog-mode text exists for the
same rule in 1364-2005; it was not checked against that edition.

**What the pass does.** At each `Instancelist` (after the interface
re-tag) and each continuous `Assign` (the exact node type: procedural
assignments are its subtypes), every candidate identifier — unscoped, not
hierarchical — that binds nothing gets an `ImplicitNet` with an
`ImplicitType` (scalar), inserted before the instantiation in the item
list of the innermost scope that holds items: a module, an interface or a
generate block. A generate *region* is not one — §27.3: "no semantic
difference in the module when a generate region is used" — so its
references declare in the enclosing module or block, and its declarations
and instance names are bound, and marked declared as the walk passes
them, in that enclosing scope: a wire or an instance declared in a region
and connected after it is a declared name, not a second implicit net. `DefaultResolution`
then gives the net its type (ADR-0012 §11). Bound without a `ScopeTable`
entry, and so tracked beside it per scope: instance names (an interface
instance is a legal connection), header port names (a non-ANSI header
lists every port; its body direction declaration binds none), and the
implicit nets already declared. A for loop's initialized variable counts
as declared for its body, because `for (genvar i = 0; …)` is parsed to
`i = 0` with no declaration of `i`.

**Declared after use is an error.** §6.5: "Data shall be declared before
they are used, apart from implicit nets", and redeclaring a name in its
name space is illegal. A name used in one of the two positions before its
declaration in the same scope would declare an implicit net that the
declaration then redeclares, so it is refused: *'mid' is used before its
declaration at line 3 …*. Measured: iverilog refuses it too ("Check for
declaration after use"); Verilator accepts it silently. The scope walk
records each declaration as it passes it, which is what makes the order
visible; the check applies only in the two §6.10 positions.

**Not covered.** The port-expression-declaration case of §6.10 (the first
bullet, ANSI headers of the form `.p(expr)`), primitive-instance terminal
lists (no gate primitives are parsed), and program and checker instances
(not parsed). An unbracketed generate branch is a generate block of its
own (A.1.4 `generate_block ::= generate_item | …`): the parser wraps it
in an unnamed `Block`, so its references declare there, and
`BranchSelection` keeps that net apart from a same-named one of the
enclosing scope when it dissolves the block (ADR-0018).

**Validation.** `PassesTransformation_ImplicitNet.*` (14 cases: a bare
connection, a nested one, assignment left-hand sides, `default_nettype
tri` and `none`, declared after use, declared names — non-ANSI ports, a
localparam, an explicit wire — an interface instance, a generate block, a
generate region, a wire and an interface instance declared in a region
and connected after it, a region declaration used before it, an inline
genvar). Mutation-tested: each of the
connection check, the assignment check, the order check, the loop-variable
exclusion, the instance names, the innermost-owner choice, the generate
region exclusion and the typing in a generate block fails a case when
removed; a body-`Port` name collection that removed nothing was dropped as
dead. Every component of verilog-ip that the previous release flattened
(46 of 64) flattens to the same output; the 18 others fail identically
before and after.
