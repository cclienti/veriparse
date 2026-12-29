# Veriparse Passes Reference

## Architecture

All passes follow the same pattern: they inherit `TransformationBase` and implement a `process(node, parent)` method that is called recursively via `recurse_in_childs()`. Entry point is `run(node)`.

Analysis passes are static utility classes (no base class) that extract information from an AST without modifying it.

---

## Analysis Passes

### `Dimensions`
Analyzes signal and array dimensions within a module.

- Extracts packed/unpacked dimension info (`msb`, `lsb`, `width`, `is_big`, `is_packed`) for each signal.
- Produces a `DimMap` (signal name → `DimList`) via `analyze_decls()`.
- Can also analyze expression dimensions (`analyze_expr()`) and generate a declaration AST node from a `DimList` (`generate_decl()`).

**Diagnostic contract.** A width that does not fold is an *answer*, not an
anomaly: a parametric module has no constant width until its parameters are
inlined, so the extraction predicates report nothing and `analyze_decls()`
simply leaves the declaration out of the map (traced at debug level). Saying
what could not be sized, and why it mattered, belongs to the caller that needed
the width — `StructLowering` names the struct member, `TypedefInliner` the
alias, `TypeParamInliner` the type parameter, `ModuleInstanceNormalizer` the
port. A caller must therefore distinguish *absent because unmeasurable* from
*absent because undeclared* before blaming either.

**An empty `DimList` is a 1-bit value.** `extract_arrays()` drops width-1
dimensions, so an expression `analyze_expr()` has no rule for contributes the
same empty list a genuine 1-bit value does — and that reading is right far more
often than it is wrong: an operator result usually *is* one bit, and
`Concat`/`Repeat` compose the total from it correctly. Failing instead would
reject `{8{a & b}}`, whose width is unambiguous.

The consequence is that a caller cannot trust a width to be *measured*, only to
be *plausible*. So a caller that must act on it checks the width it ends up
with against what the construct allows, rather than against nothing:
`ModuleInstanceNormalizer` applies IEEE 1364-2005 §7.1.6 to instance arrays —
equal to the port connects to each instance, port×N part-selects per instance,
and "too many or too few bits to connect to all the instances shall be
considered an error". Skipping that last case is how a 24-bit value came to be
truncated into an 8-bit wire that every element then read, with the flatten
reporting success.

---

### `Module`
Queries the module-level AST for declarations and structure.

Key static getters:
- **Modules:** `get_module_nodes`, `get_module_dictionary`
- **Interfaces:** `get_interface_nodes`, `get_interface_dictionary` (ADR-0002,
  consumed by `InterfaceElaboration`)
- **Ports/IO:** `get_port_nodes`, `get_iodir_nodes`, `get_input_nodes`, `get_output_nodes`, `get_inout_nodes`
- **Parameters:** `get_parameter_nodes`, `get_localparam_nodes`
- **Variables:** `get_variable_nodes`, `get_variable_nodes_within_module`
- **Functions/Tasks:** `get_function_nodes`, `get_function_dictionary`, `get_task_nodes`
- **Calls:** `get_functioncall_nodes`, `get_taskcall_nodes`, `get_systemcall_nodes`
- **Instances:** `get_instance_nodes`
- **Values:** `get_lvalue_nodes`, `get_rvalue_nodes`, `get_rvalue_identifier_nodes`

---

### `Function`
Queries inside a `Function` node (stops at `Module` and `Task` boundaries).

- `get_iodir_nodes` / `get_iodir_names`
- `get_variable_nodes` / `get_variable_names`
- `is_like_automatic()` — returns true if a call can be evaluated in a frame of its own: only input arguments, only its own names assigned, and an automatic function or a static one with no initialized variable (ADR-0028 §2)

---

### `Task`
Queries inside a `Task` node (stops at `Module` and `Function` boundaries).

- `get_iodir_nodes` / `get_iodir_names`
- `get_variable_nodes` / `get_variable_names`

---

### `FunctionCall`
Extracts identifier nodes/names from a `FunctionCall` argument list.

---

### `Instance`
Extracts identifier and port argument nodes/names from an `Instance`.

---

### `SystemCall`
Extracts identifier argument nodes/names from a `SystemCall`.

---

### `Call`
Extracts identifier argument nodes/names from any Call-category node — the
neutral `Call` the parser produces, plus its `FunctionCall` and `TaskCall`
refinements (ADR-0006 re-tags the first into the other two).

---

### `Lvalue`
Analyzes an `Lvalue` node to separate true lvalue identifiers from rvalue identifiers embedded in lvalue expressions (e.g. index `i` in `p[i]`).

- `get_identifier_nodes` / `get_identifier_names` — all identifiers (lvalue + embedded rvalue)
- `get_lvalue_nodes` / `get_lvalue_names` — true lvalue identifiers only
- `get_rvalue_nodes` / `get_rvalue_names` — embedded rvalue identifiers only

---

### `UniqueDeclaration`
Collects all declared identifiers (I/O, variables, instances, tasks, functions) into a set, and provides helpers to generate unique identifiers (with optional random suffix).

---

### `SynthesizableCheck`
Rejects constructs outside the synthesizable RTL subset before flattening
(ADR-0007). Blacklist model; first entry: virtual interfaces (IEEE 1800-2017
§25.9). Opt-in per tool: `veriflat` runs it on the input (and again on the
*output* under `--fsm`, `verilower`'s placement — the rules in force
are mode-independent, so a marked input passes), `veridump`/`veriobf`
stay permissive.

### `OutputCheck`
Verifies that a flattened module is self-contained (ADR-0021): the sum of the
transformation passes' post-conditions, checked on the result. Mutates
nothing. `veriflat` runs it last, before the generator; a violation fails the
run and no output file is written.

- Every identifier, function call and task call binds to a declaration
  visible from where it is written; a hierarchical name binds from its first
  label (a named block or an instance), and a path through named blocks
  ends on a name the last block declares (ADR-0025). The name of the module
  is a legal first label.
- A block name is declared once among the items of a module and among the
  statements of a block.
- No typedef, type name, type parameter, import or package-scoped name is
  left.
- A cast size and a dimension read constants only: parameters, genvars,
  enum items, constant function calls, system functions.
- A loop still present binds the variable its header declares
  (`for (int i = 0; …)`, ADR-0024); any other loop variable needs a
  declaration around the loop.

---

### `Search<blacklist...>` (template base)
Internal template base for all analysis passes. Implements recursive AST walking with a configurable blacklist of node types to stop at. `StandardSearch` stops at `Function` and `Task`.

---

## Transformation Passes

### `TransformationBase`
Abstract base class. Provides:
- `run(node)` — entry point, calls `process(node, nullptr)`
- `recurse_in_childs(node)` — calls `process()` on each child
- `pickup_statements()` — replaces a node in its parent with a list of statements, merging blocks as needed

---

### `ConstantFolding`
Evaluates constant expressions in-place using `ExpressionEvaluation`.

- For every non-`Constant` node, attempts to evaluate the expression.
- If successful, replaces the node with the folded constant.
- The context decides the width (ADR-0027): a self-determined position (concatenation item, index, range bound, cast, system-call argument, condition, shift amount) folds at the expression's own width; the source of an assignment to a whole variable or net of known width folds at the wider of the two; anywhere else only a constant valid in every context replaces the expression, the rest is left as written.
- Accepts an optional `FunctionMap` to evaluate function calls.
- Folds explicit enum item values (e.g. `A = WIDTH-1`) so that `EnumElaboration` can read them as `IntConstN`.

---

### `EnumElaboration`
Resolves enum item ordinal values in-place. **Must run after `ConstantFolding`.**

- Walks every `EnumDef` node in declaration order.
- If an item has an explicit `IntConstN` value, that value becomes the running counter base.
- An explicit `'0` / `'1` / `'x` / `'z` (ADR-0019) is replaced by the sized literal filling the enum's base type (`int` when unspecified); `'0`/`'1` set the counter, `'x`/`'z` behave as any x/z value. A base type whose width does not fold is an error.
- If an item has no value, injects an unsized `IntConstN` with the current counter value.
- Increments the counter after each item.
- Errors if an explicit value is not yet an `IntConstN` (i.e. `ConstantFolding` was not run first).

---

### `EnumInliner`
Replaces enum item name identifiers with their resolved `IntConstN` constants throughout the AST. **Must run after `EnumElaboration`.**

- Collects all `EnumDef` item name → `IntConstN` mappings in a single pass.
- Replaces every simple `Identifier` (no scope qualifier) whose name matches an enum item with a clone of the constant.
- Skips `EnumDef` subtrees — the typedef declarations they preserve are consumed and dropped by `TypedefInliner`.

---

### `TypeParamInliner`
Reduces every type parameter (`parameter type T`, ADR-0010) to a `Typedef` — the instantiation actual (matched by name in the same ParamArg list `ParameterInliner` consumes) or the declared default — so `TypedefInliner` performs all substitution. **Must run before `ParameterInliner`.**

- Header formals splice after the leading typedef run at the body head; body `localparam type` reduces in place.
- Errors: no default and no override (§6.20.3), a non-type actual for a type formal, an override of a `localparam type`.
- A bare-identifier type actual (`.T(word_t)`) is resolved to a concrete type in the *parent's* scope by `TypedefInliner` (one-namespace rule, §3.13); a type actual for a value formal errors in `ParameterInliner`.

---

### `TypedefInliner`
Substitutes every user-defined type name with its underlying data type and drops the typedef declarations (ADR-0009). **Must run after `EnumInliner`.**

- Lexical typedef bindings: nested scopes (generate regions, begin/end blocks) shadow; body references must follow their typedef (IEEE 1800-2017 §6.18); header ports/params resolve against the whole module scope (package/unit typedefs are spliced at the body head).
- Substitutes a clone of the aliased type at every `NamedType` use (decl types, cast targets, `type()` operands); chains collapse eagerly; an array typedef's unpacked dims append after the declaration's own; packed dims written after the type name (`byte_t [5:0]`) go in front of the alias's own (ADR-0020).
- Folds `$bits(T)` of a typedef name to the alias width; a value declaration of the same name (header port or parameter, body declaration, genvar, `for`-header variable) shadows the typedef; any other type query of a typedef is rejected (ADR-0020).
- After the pass no `Typedef` item, no `NamedType` reference and no system-call argument naming a typedef remains, so `Dimensions` and the flattener only see concrete types.

---

### `StructLowering`
Lowers packed struct/union declaration types to their equivalent packed vectors and rewrites member accesses to constant part-selects (ADR-0011). **Must run after `TypedefInliner`.**

- First member at the MSBs (IEEE 1800-2017 §7.2.1); a packed union overlays equal-width members on the full range (§7.3.1); nested aggregates fold to absolute offsets; a directly enclosing bit/part-select folds into the member offset; signed members re-wrap in `signed'()` in expression position.
- Lexical scopes (module/interface, blocks, generate regions, subroutine bodies); identifiers whose root binds to no lowered declaration stay untouched (interface accesses, hierarchical references).
- Errors: unpacked aggregates, tagged unions, unknown members, non-integral or non-constant-width members, union width mismatches.

---

### `BranchSelection`
Evaluates `if`/`case` conditions that are constant after folding and replaces the branch node with the selected branch's statements.

- Depends on `ExpressionEvaluation`.
- Accepts an optional `FunctionMap`.
- A `case` item `'0`/`'1` takes the width of the longest of the case expression and the items (§12.5, ADR-0019); an item that does not evaluate leaves the `case` unresolved rather than selecting `default`.
- A hierarchical name through a dissolved generate block follows the
  declaration to its new name: `blk.x` becomes `blk__x`, and a longer path
  loses the dissolved label (ADR-0025 §3).
- Dissolving the selected block of a generate conditional moves its
  declarations into the enclosing scope, so they are renamed after the
  block first — `blk__x`, or `genblk<n>__x` for an unnamed block (the
  §27.6 name form; `<n>` counts the unnamed blocks dissolved in the
  module) — with the references that bind to them; when the module has that
  name, the next free one is taken (`blk__x_0`). A block that declares
  nothing renames nothing, and a procedural conditional's block is
  spliced as it is (ADR-0018).

---

### `GenerateRemoval`
Removes a `generate`/`endgenerate` wrapper by splicing its items into the
parent, but only once nothing inside it still needs elaborating.

- Removable means: the subtree holds no `if`, `for`, `while`, `repeat` or
  `case` form left at *generate* level — those are what `BranchSelection` and
  `LoopUnrolling` were supposed to have resolved, so one surviving there means
  the generate is not ready to inline.
- The scan **stops at** `Initial`, `Always`/`AlwaysFF`/`AlwaysComb`/
  `AlwaysLatch`, `Task` and `Function`. Control flow inside a process or a
  subroutine is ordinary procedural code, not generate structure, and does not
  block removal — a generate holding an `always` full of `if`s is removable.
- The `GenerateStatement` case does not recurse: `process()` handles the node
  and returns, so a generate nested inside another is not examined during the
  same visit. Only `run()`'s single top-down walk is performed.

---

### `LoopUnrolling`
Statically unrolls `for` loops whose bounds and step are constant, and
`repeat (N)` loops whose count folds to a constant.

- The loop variable holds each value at its declared width and sign (`DeclaredTypes`, ADR-0027 §3): a genvar is a signed integer, a 4-bit variable wraps.
- Evaluates loop bounds and `repeat` counts via `ExpressionEvaluation`; a
  loop whose bounds, condition or count does not fold, or whose body
  assigns its variable or declares another of its name, is warned about
  and left intact rather than partially unrolled.
- An index declared outside the loop and read after it holds the value the
  loop left (ADR-0005 §3.2).
- Lowers `break`/`continue` (ADR-0005 §3.2): `continue` is rewritten into the
  body before unrolling, each iteration guarding its own remainder; `break` is
  lowered across the flat unrolled list afterwards. A body mixing both, or
  using either in a shape the lowering does not cover, is **not** unrolled —
  the pass warns and leaves the loop intact (the mixed/nested forms deferred
  by ADR-0005 §3.2.1).
- A loop that is left intact keeps the variable its header declares
  (`ForStatement.var_decl`, ADR-0024).
- A hierarchical name into a named block that stands outside every
  unrolled loop is left as written (ADR-0025 §2). One into an iteration
  (`g[0].t`) follows the declaration to its new name; one that starts inside
  an iteration is completed first (ADR-0030 §3).
- A loop marked `(* veriparse_no_unroll *)` is left rolled deliberately: the
  attribute hands it to a downstream behavioural lowering (ADR-0014 §7.2).
- Gives the declarations of each iteration a name of their own: `t_i_0`, or
  the next free one (ADR-0030 §3). The named blocks of a process take the
  suffix from the second iteration on. A static variable that one iteration
  may read as the one before left it keeps a single declaration.
  A caller may seed the renamer with a pre-collected declaration set
  (`FsmTaskInliner` passes the module-wide one, so per-copy names cannot
  collide with declarations outside the node being unrolled).
- Tracks scope renaming via `ScopeMap` and fixes scoped identifiers after unrolling.
- Accepts an optional `FunctionMap`.

---

### `ParameterInliner`
Inlines `parameter` values into the module body.

- Accepts an optional `ParamArg::ListPtr` (instantiation overrides); falls back to default parameter values.
- Resolves inter-parameter dependencies (O(n²) substitution).
- A parameter declared with a type or a range holds its value converted to that type (IEEE 1800-2017 §6.20.2, ADR-0026): the value is inlined as the sized constant, or cast to the type when it does not fold yet.
- A parameter that is kept (listed without a value) stays a name in the parameters that read it.
- A parameter whose value or range reads a kept parameter, and whose type takes no cast, stays declared as a `localparam` of the module body (ADR-0026 §3).
- `inlined()` gives the parameters the run replaced, for `ConstantSelectNaming`.
- A value that is an unbased unsized literal (`'0`/`'1`/`'x`/`'z`, ADR-0019) is first replaced by the sized literal of the parameter's width (a size cast over the range when it does not fold yet), and only then spreads to other parameters and the body; a larger value holding one is cast whole to that width. Untyped, a bare literal is one bit and a nested one an error.
- Removes parameter declarations after inlining.

---

### `ScopeResolution`
Gives the declarations of the inner scopes of a module names that nothing else in the module has (ADR-0030 §2), so that the passes after it can work by name.

- Scopes are those of IEEE 1800-2017 §23.9: blocks, subroutines, `for` headers, generate blocks. A simple name binds to the innermost one, from its declaration on; in a generate block, whose items have no order, from the start.
- The names of the module itself never change. An inner one whose name is taken becomes `t_0`, `t_1`, …, with its references: types, default values, paths (`blk.t`, `f.arg`).
- The indices of two loops that are not inside one another may share a name.
- The label of a block inside a process changes too when it would meet another one once the scopes are dissolved, with the paths and the `disable` statements that name it. Not in a marked process, where it names states.
- A path written inside the block of a process it names (`blk.t` in `blk`) becomes the plain name of the local.
- `renamed()` gives the new names by block or subroutine: `ModuleFlattener` follows a path written in the parent module through the generate blocks with it, and refuses one into a block of a process or into a subroutine.
- Errors: a name declared twice in a scope, a local read outside the scope that declares it.

---

### `LocalparamInliner`
Same as `ParameterInliner` but for `localparam` declarations.

- Resolves inter-localparam dependencies.
- Sizes an unbased unsized literal value the same way (ADR-0019).
- Converts each value to the localparam's type the same way (ADR-0026).
- Removes localparam declarations after inlining, except one that must stay declared (ADR-0026 §3).

---

### `ConstantSelectNaming`
Declares a `localparam` for the constant a select is left applied to (ADR-0026 §4).

- A parameter read with a signal (`K[i]`) leaves a select on its inlined value. Icarus Verilog and Yosys refuse `{ 8'ha5 }[i]`, and Verilog-1364 has no form for it.
- The constant (a literal, or a concatenation or replication of literals) is declared once, untyped, first among the module items, and the select reads the name.
- The name is the parameter's when the inliners reported that value, a generated one otherwise.

---

### `VariableFolding`
Propagates constant values of local variables through a procedural block.

- Maintains a `StateMap` (variable name → current constant value).
- A variable holds a value at its declared width and sign (`DeclaredTypes`, ADR-0027 §3); a variable whose type is not known is taken as an integer.
- Replaces rvalues with their folded constant when the state is known.
- Handles `if`, `for`, `while`, `do … while`, `repeat` statements. No `case` form is folded.
- Jump-aware (ADR-0005): `break`, `continue` and `return` set an interpreter
  flow state that halts the enclosing sequence, so constants are not
  propagated past a jump.
- Accepts an optional `FunctionMap`.

---

### `ExpressionEvaluation`
Core expression evaluator (not a pass — used by other passes).

- Evaluates an expression tree to a constant (`IntConstN` or `FloatConst`) recursively.
- An expression whose operands are all sized is evaluated at its width and sign (IEEE 1800-2017 §11.6, §11.8; ADR-0027). The entry names the context: `evaluate_node` (self-determined), `evaluate_node_at(width)` (assigned to a destination of that width), `evaluate_any_context` (a constant only when its value is the same in every context), `evaluate_assigned` (assigned to a destination of unknown width).
- An unsized number is a 32-bit operand, signed when it is a plain decimal number (§5.7.1, Table 11-21). An expression of plain numbers is written back as a plain number.
- Supports a `ReplaceMap` to substitute identifiers with constants.
- Supports a `FunctionMap` to evaluate function calls.
- Handles system calls (`$clog2`, `$unsigned`, `$signed`).
- An unbased unsized operand `'0`/`'1` is one unsigned bit when self-determined and fills the width of its context otherwise (§5.7.1, ADR-0019); `'x`/`'z` do not evaluate.

---

### `ASTReplace`
Utility (not a pass) that walks an AST and replaces all `Identifier` nodes matching a given name with a clone of a replacement node.

Variants:
- Single name replace
- Bulk replace via `ReplaceMap`
- Works on `Node::Ptr` or `Node::ListPtr`

---

### `AnnotateDeclaration`
Renames all declared identifiers in a module using a regex search/replace pattern.

- Optionally ignores I/O port declarations.
- Applies the rename consistently across all uses in the module.

---

### `AnnotateScope`
Renames all scope labels (named block names) in a module using a regex
search/replace pattern, and rewrites the `HierLabel` nodes of hierarchical
references and the `disable` statements through the same dictionary, so
`blk.sig` and `disable blk;` still resolve after the block has been renamed.

---

### `ScopeElevator`
Removes unnecessary named or unnamed `begin`/`end` blocks by lifting their contents to the enclosing scope.

- Handles scoped identifiers — renaming variables that were declared in the removed block to avoid collisions.
- Maintains a scope stack to correctly resolve multi-level nesting.

---

### `DeclarationHoisting`
Puts the declarations of a procedural block or of a subroutine before its statements (IEEE 1800-2017 A.6.3, ADR-0030 §4).

- `ScopeElevator`, `LoopUnrolling` and `BranchSelection` dissolve a block where it stands, which leaves its declarations after a statement. The names are unique by then, so a declaration moved up hides nothing.
- The initial value of an automatic variable becomes an assignment left in place; that of a static one stays with the declaration (§6.21). A variable that does not say its lifetime has the one of the subroutine, and is static in a process, except a marked one.

---

### `ModuleIONormalizer`
Normalizes module port declarations into a canonical form.

- Merges `Ioport` pairs (port + variable declaration) by removing redundant inline declarations.
- Handles `parameter` ports; a `localparam` of the parameter port list stays
  in the header for `LocalparamInliner` (ADR-0022 §4).
- Creates default net-type variables for ports that lack an explicit variable declaration.

---

### `SubroutinePortNormalizer`
Moves the arguments a task or a function declares in its body (`task t;
input [7:0] d; …`, IEEE 1800-2017 §13.3, §13.4) to its argument list, in
the order of their declarations; a `reg` or net declaration of the same
name gives the argument its type. A subroutine that has an argument list
is left as it is, and so is one whose argument types read a parameter
declared in its body. The FSM passes run it on a module that holds a marked
process, so they read every formal from `get_args()`.

---

### `ModuleInstanceNormalizer`
Normalizes module instantiations.

- Splits instance lists (multiple instances in one `Instancelist`) into individual instances.
- Splits array instances into scalar instances.
- Converts positional port connections to named connections.
- Converts positional parameter overrides to named overrides.
- Handles `defparam` statements.
- Replaces complex port expressions with intermediate wire declarations + assignments.

---

### `PackageInliner`
Resolves SystemVerilog `package`/`import` (ADR-0004): collect-then-resolve per
compilation unit in command-line order (§26.3), lazy wildcard imports, eager
explicit imports, re-export folding with origin dedup (§26.6), transitive
same-package dependency copy. Output is package/import-free; a `pkg::x` in
a module where an inner scope declares an `x` keeps a mark that it reads the
copy in the module, which `ScopeResolution` consumes (ADR-0030). Entry:
`run_units(sources)`.

---

### `NameResolution`
Symbol-aware resolution of the parser deferrals (ADR-0006): design index +
lexical scope stack; re-tags `Call → Function/TaskCall`,
`Instance → InterfaceInstance`, bare interface ports → `InterfaceType`,
`TypeCast → SizeCast`, `TypeOpExpr → TypeOpType`; validates modport placement
(§25.5) and interface-as-data-type (§25.9); declares the §6.10 implicit nets of
undeclared names in port connection lists and continuous-assignment left-hand
sides, refusing a name used there before its declaration (ADR-0006 §9). A
`hier`-carrying call is left
neutral: `retag_statement_call` (the one re-tag rule, §13.4.1 warning
included) is also what `HierCallResolution` applies once the callee is in
hand (ADR-0015 §3.4). Entry: `run_design(sources)`.

---

### `DefaultResolution`
Implicit-default resolution (ADR-0012): replaces every deferred implicit
default with what the standard says it means — `ImplicitType` → `logic` with
signing/packed dims carried verbatim (§6.8; SV mode only, so 1364-2005 designs
render as 1364-2005; value parameters follow §6.20.2: only a ranged implicit
type resolves), `ImplicitNet` → a net of the prevailing `` `default_nettype ``
(§22.8, `none` is a hard error), and the §23.2.2.3 ANSI port defaults
(first-port `inout`, direction inheritance, output-with-explicit-data-type and
`ref` ports become variables), and the standalone `ImplicitNet`s
`NameResolution` declares (ADR-0012 §11). Interface ports and backed non-ANSI
direction declarations stay untouched. Context-local, no symbol table. Entry:
`run_design(sources)`.

---

### `InterfaceElaboration`
Lowers SystemVerilog interfaces to plain signals during flattening (ADR-0008).
Each interface definition transplants into a pseudo-module (modports validated
and stripped) that joins the flattener's modules map, so instances elaborate
through the regular per-instance clone → parametrize → resolve → inline path —
body logic once per instance, per-instance parameterization (§25.8). A child's
interface port dissolves by hier-label aliasing: `port.member` references
retarget onto the connected instance's flattened signals (never copies,
§25.3.2) with modport-visibility checks (§25.10); interface arrays connect
element-wise (§23.3.3.5). `for_each_binding`/`is_member_decl` are the shared
interface-binding enumeration `HierCallResolution` also classifies against.
Invoked from `ModuleFlattener`; not a standalone pass.

---

### `HierCallResolution`
Resolves hierarchical subroutine calls (ADR-0015): a call whose root names a
non-virtual interface port (`bus.ping()`) splices the interface's subroutine
into the module — `PackageInliner`'s shape on the `.` axis.

- The clone's free member references become `bus.member` hierarchical
  references (shadowed per scope by formals and block locals; `disable`
  targets are block-namespace names and never rewrite); its lifetime is
  frozen from the interface's (`SpliceUtils`), its name is
  `<port>_<name>` uniquified, and the call re-tags to
  `TaskCall`/`FunctionCall` via `NameResolution::retag_statement_call` —
  the kind is resolution knowledge here, not lexical.
- Member/kind classification comes from
  `InterfaceElaboration::for_each_binding`, the same enumeration the
  flattener uses. Subroutine lookup descends bare generate regions
  (§27.3).
- Everything else is a hard error: module-instance roots, local interface
  instances, indexed or multi-level paths, and bodies reaching interface
  parameters, types, enum items or sibling subroutines (the ADR-0015 §8
  closure).
- Runs inside `ResolveModule` between the generate pruning and the FSM
  slot; memoized per (root, subroutine), so unrolled call-site clones
  share one splice.

---

### `ImplicitFsmElaboration`
Compiles a `(* veriparse_fsm *)`-marked multi-cycle `initial` process into an
explicit synthesizable FSM (ADR-0014). The user-facing reference is
[verilower.md](verilower.md).

- Cuts the process at every `@(posedge clk)` and walks the path cover:
  each path between two consecutive cut points becomes a guarded transition,
  with infeasible paths pruned structurally.
- Init segment → reset branch (signal/level/kind given by attributes);
  uniform `iff` conditions → a single chip enable.
- A structural pre-lowering runs per marked process before the walk, each
  stage its own runnable pass: `SubroutinePortNormalizer` (arguments
  declared in a task body join its argument list), `FsmLocalTypes` (a size query
  of a local in a type becomes the size of its declared type — ADR-0030 §5), `FsmTaskInliner` (a task call expands to one labelled
  block per call site, formals lowered per kind, cut-spanning static locals
  hoisted — ADR-0014 §7.4), `FsmAssertionLowering` (an assertion whose action
  waits, jumps or commits becomes an `if`), `FsmLoopLowering` (rolled-loop countdowns,
  `do … while` as a `forever` — ADR-0031).
- Bounded loops arrive unrolled (`LoopUnrolling`); `(* veriparse_no_unroll *)`
  loops get an induced countdown or drive the author's index register, one
  counter per nesting depth. `break`/`continue` are CFG edges;
  `forever`/`while`/`do … while` form real back-edges.
- Blocking temporaries (`=` on in-process declarations) materialize as typed
  wires substituted at their uses. A module-level `=` is a decoded output,
  moved to an `always_comb` over the state register (ADR-0014 §6.2).
- A `<=` target is a signal or a bit, part, indexed part or element select
  of one, emitted as written (ADR-0014 §6.4).
- `$display`, `$finish`, `$error` and immediate assertions are copied into
  the state that runs them (ADR-0014 §6.5).
- Interface ports pass through untouched: their members are signals of the
  machine, keyed by their whole path (`bus.ack`), never by the leaf name a
  local signal may share (ADR-0014 §6.3).
- State names derive from block labels; encodings: binary, one-hot, gray,
  output. When the encoding leaves values of the state register unused, the
  state `case` ends with a `default` arm that returns to the entry state
  (ADR-0014 §10). The state register carries the attributes of
  `FsmOptions::state_attributes` (`--fsm-state-attribute`), none by default.
- Everything outside the supported subset is a hard error citing the
  governing rule (ADR-0014 §9): impure calls,
  zero-delay loops, multiple clocks, `fork`/`join`, `disable`, …
- Between the walk and the emission the machine is a value, `FsmMachine`,
  changed by `FsmTransform` steps and checked after each (ADR-0014 §10.4):
  `unreachable` always, `merge-equivalent` when `FsmOptions::merge` asks
  for it (`--fsm-merge`). A new optimization of the machine is a new step.
- Fills an `FsmReport` (states, transitions, reset, per-process) that
  `verilower` serializes as JSON and graphviz.
- Opt-in: only runs when enabled in `ResolveModule` — the `verilower`
  driver does, and `veriflat --fsm` enables it inside `ModuleFlattener`'s
  per-instance resolution, compiling every marked instantiation at its own
  parameters.

---

### `ModuleFlattener`
Flattens a module hierarchy by inlining all sub-module instances.

- Requires a `ModulesMap` of all available modules.
- For each instance: inlines parameter/localparam values, renames declarations to avoid collisions, replaces port connections with assignments.
- Every instance name (port, signal, function, task, block) is prefixed with
  the instance name; one the enclosing module already uses is moved to a
  fresh unique name, and hierarchical references follow the move (ADR-0022 §5).
- Each instance records the name every one of its declarations and block
  labels took; a hierarchical name is resolved from that record, never from
  the shape of a flat name. The path may go on past the instance path into
  a scope of the instance: `u.g.w` reaches the declaration of a dissolved
  generate block (`u_g__w`), `u.blk.tmp` a named block that is still there
  (`u_blk.u_tmp`), `u.u_bb.inner` a kept instance (`u_u_bb.inner`). A path
  that names nothing the instance declares is an error (ADR-0025 §4).
- Handles `defparam`.
- Optionally runs dead-code elimination after flattening.
- Builds an instance tree (`TreeNode`) recording the full hierarchy; the
  hierarchical-reference matching is index-aware (`u[2].sig` → `u2_sig`).
- Calls `ResolveModule` internally for each sub-module before inlining.
- Elaborates interfaces through `InterfaceElaboration` (ADR-0008): interface
  instances flatten as pseudo-modules, interface ports dissolve by aliasing.

---

### `ResolveModule`
High-level pass that applies the full resolution pipeline to a single module.

Exact pipeline order:

```
ModuleIONormalizer
ScopeResolution       ← names of the inner scopes made unique (ADR-0030)
TypeParamInliner      ← SV: reduce type parameters to typedefs (ADR-0010)
ParameterInliner
LocalparamInliner
ConstantFolding
EnumElaboration       ← SV: fill auto-increment enum values
EnumInliner           ← SV: replace enum names with IntConstN
TypedefInliner        ← SV: substitute typedefs with concrete types (ADR-0009)
StructLowering        ← SV: packed structs/unions to vectors (ADR-0011)
ScopeElevator
LoopUnrolling
BranchSelection
GenerateRemoval
HierCallResolution    ← interface subroutine calls splice in (ADR-0015)
  └─ when it spliced: ScopeResolution → EnumElaboration → EnumInliner →
     TypedefInliner → StructLowering → ScopeElevator → LoopUnrolling run again
     over the new text, and the function dictionary is rebuilt — spliced bodies lower
     exactly as local text did
DeclarationHoisting   ← declarations of the dissolved blocks go to the head (ADR-0030)
ImplicitFsmElaboration ← optional, opt-in (ADR-0014); on in verilower and veriflat --fsm
ConstantFolding       ← second pass after branch/generate removal
VariableFolding
DeadcodeElimination   ← optional
ConstantSelectNaming  ← a constant still read by a select gets a localparam (ADR-0026)
ModuleInstanceNormalizer
```

---

### `DeadcodeElimination`
Removes unused declarations and dead statements.

- Collects all identifier references in the module.
- Removes statements that drive signals never read (iterates to fixed point).
- Removes declarations of signals that are never referenced.
- Removes empty blocks, empty statements, and empty pragma attributes.

---

### `WireSplit`
Splits inline wire declarations with initializers:

```verilog
wire [N:0] x = expr;
```
into separate declaration and continuous assignment:
```verilog
wire [N:0] x;
assign x = expr;
```
Applied **after** `ModuleFlattener` in `veriflat` (not inside `ResolveModule`) to fix forward-reference issues in the final flat output.

---

### `ModuleObfuscator`
Renames all local identifiers (variables, instances, named blocks, tasks, functions) to random strings.

- Configurable identifier length.
- Optionally uses a hash-based naming scheme instead of random.
- Preserves port names (I/O) unchanged.
- Refuses a module holding a hierarchical subroutine call (`bus.ping()`):
  its leaf names a declaration of another scope, which a local rename map
  would corrupt (ADR-0015 §5.3).

---

## `veriflat` Top-Level Pipeline

```
PackageInliner (run_units)         ← package/import resolution per unit
NameResolution (run_design)        ← re-tags the parser deferrals
DefaultResolution (run_design)     ← resolves the implicit defaults
SynthesizableCheck                 ← rejects non-synthesizable constructs
ModuleFlattener                    ← flattens hierarchy (incl. interfaces
  └─ per sub-module: ResolveModule    via InterfaceElaboration)
DeadcodeElimination                ← optional (--deadcode-end)
WireSplit                          ← post-flatten cleanup
OutputCheck                        ← fails the run on a dangling name, a
                                      leftover type, a non-constant size
VerilogGenerator                   ← emit output file
```
