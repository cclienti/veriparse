# ADR-0020 — `$bits` of a typedef, and packed arrays of an alias

- **Status**: Implemented (2026-12-05: `TypedefInliner` folds `$bits(T)` and
  merges use-site packed dims; `StructLowering::aggregate_width`; tests).
- **Date**: 2026-12-05
- **Scope**: the SystemVerilog parse mode and every tool that runs
  `TypedefInliner` (`veriflat`, `verilower`). Verilog-1364 has neither
  construct.
- **Normative reference**: IEEE 1800-2017 §3.13 (name spaces), §6.18
  (user-defined types), §7.4.1 (packed arrays), §20.6.2 (`$bits`), A.2.2.1
  (`data_type ::= … type_identifier { packed_dimension }`), checked against
  `docs/1800-2017.pdf` (2026-12-05).
- **Amends**: ADR-0009 (typedef inlining). Fills the "whatever `$bits`
  support exists today" rows of ADR-0010 §7 and ADR-0011 §5.

## 1. Problem

Two typedef uses came out of flattening wrong, without any diagnostic.

**`$bits(T)` was left dangling.** `$bits(word_t)` parses as a system call
whose argument is an identifier. `TypedefInliner` only rewrote `NamedType`
nodes, so it left that identifier alone, then dropped the typedef. The
flattened output referenced a name that no longer exists, wherever the call
appeared: a declaration range, an expression, a size cast.

```systemverilog
typedef logic [5:0] small_t;
logic [$bits(small_t)-1:0] v;   →   logic [$bits(small_t)-1:0] v;  // small_t gone
```

The `$bits(hdr_t)` idiom is common in protocol designs that lay out headers
as packed structs, so those designs could not be flattened.

**Packed dims after a type name were dropped.** `byte_t [5:0] mac` (A.2.2.1)
declares a packed array of the alias. Substitution replaced the `NamedType`
with a clone of the alias's type and lost the dims written at the use site:

```systemverilog
typedef logic [7:0] byte_t;
byte_t [5:0] mac;               →   logic [7:0] mac;   // should be [5:0][7:0]
```

The result was a silently narrower signal, and a wrong `$bits` for a chained
alias (`typedef byte_t [1:0] half_t`).

## 2. Decision 1 — `$bits` of a typedef folds to a constant

`TypedefInliner` handles a `SystemCall` whose argument is a bare identifier
(no package scope, no hierarchy) bound to a typedef in the current lexical
scope. `$bits` of it is replaced by an unsized signed decimal holding the
alias's width (§20.6.2: the return type is `integer`):

- an integral alias: its base width (1 for a bit-vector type, the fixed width
  of an integer atom, §6.11) times its packed dims;
- a packed struct/union alias: its packed width (§7.2.1, §7.3.1), times its
  own packed dims. `StructLowering::aggregate_width` exposes the layout
  computation StructLowering already does, so both passes compute the width
  the same way;
- an array typedef: the above times the element count of its unpacked dims.

Package-scoped (`$bits(pkg::T)`) and imported names need no extra handling:
`PackageInliner` has already stripped the scope and spliced the typedef into
the module before this pass runs.

**Why fold, not substitute.** `$bits(data_type)` is legal, but the grammar
only takes an expression as a system-call argument, and a typedef-free
output has no name to put there. Folding is also what every downstream
consumer wants: ranges and size casts need a constant.

**Identifier vs type.** One name cannot denote both a value and a type in a
scope (§3.13). So an identifier that resolves to a typedef here is a type
argument. Value declarations (variables, nets, parameters, subroutine
arguments) are bound in the inliner's scopes and shadow an enclosing typedef
of the same name, so `$bits(word_t)` inside a function whose argument is
named `word_t` stays a query of the argument. Type lookups skip these value
bindings, so `NamedType` resolution is unchanged.

**Other type queries are rejected.** `$size`, `$left`, `$high`, `$typename`
and the other functions given a typedef name are not evaluated. Since the
typedef does not survive the pass, leaving them would emit a dangling name.
They are rejected instead: `$size of typedef 'T' is not supported: only
$bits of a type is evaluated`.

## 3. Decision 2 — use-site packed dims merge in front of the alias's

When a `NamedType` carries packed dims, they are prepended to the clone's
packed dims: the use-site dims vary slowest (§7.4.1). `byte_t [5:0]` becomes
`logic [5:0][7:0]`. A chain composes the same way at typedef registration.
`StructLowering` and `Dimensions` already handle multi-dimensional packed
vectors.

§7.4.1 limits what may be packed, and what an inline vector type can say.
Three cases are rejected:

| Alias | Why | Message |
|---|---|---|
| integer atom (`int`, `byte`, …), or an enum on the default `int` base | not a packed array, cannot be packed further (§7.4.1) | `packed dimensions on typedef 'T': only a bit-vector alias, an enum on a bit-vector base or a packed struct/union can be packed` |
| signed bit-vector alias | the elements are signed but the packed array is not (§7.4.1); `logic signed [1:0][3:0]` would make the whole vector signed, and an unsigned one would lose the elements' signedness | `packed array of signed typedef 'T' is not supported: its signed elements have no inline form` |
| array typedef | an unpacked array cannot be packed | `packed dimensions on array typedef 'T': an unpacked array cannot be packed` |

A packed array of a packed struct is legal and merges, then hits
StructLowering's existing "a packed array of aggregates is not supported"
error, as a direct `s_t [1:0]` declaration already did.

**A value hides a typedef of the same name.** One name cannot denote both a
value and a type in one scope (§3.13). The two meet in one case: the typedef
came in through a wildcard import, and there the declaration of the
importing scope is the one the name denotes (§26.3). So a value binding
always wins over a typedef in its own scope, wherever it is declared: a
header port, a header value parameter, a body declaration, a genvar. A `for`
header that declares its variable (ADR-0024) opens a scope of its own.

## 4. Consequences

- After `TypedefInliner`, no system-call argument names a typedef. The pass's
  post-condition (ADR-0009) gains this clause.
- `$bits` of a parameter-sized alias folds per instance, since
  `ParameterInliner` runs first. With a parameter kept symbolic
  (`-p '{N:}'`), the alias width is not constant and `$bits` errors, like a
  cast to the same typedef does (`the alias width is not constant`).
- `$bits` of an *expression* (`$bits(v)`) is unchanged: it names a live
  declaration, is valid in the output, and is not folded. `ExpressionEvaluation`
  knows `$clog2`, `$signed` and `$unsigned` only.

## 5. Not covered

| Feature | Behavior | Future home |
|---|---|---|
| `$bits` of a keyword type (`$bits(logic [3:0])`, `$bits(int)`) | parse error: `sysarg` takes an expression | grammar: `system_tf_identifier ( data_type [, expression] )` (A.8.2) |
| `$bits` of an expression, folded | left as written (valid output) | `ExpressionEvaluation` with declaration widths |
| `$size`/`$left`/… of a typedef | rejected (Decision 1) | the same fold, from the alias dims |
| `$bits` of a parameter that has a type (`parameter logic [2:0] P`) | the parameter is inlined as its value first, so the output reads `$bits(0)` | keep the declared width when a parameter is inlined |
| packed array of a signed alias | rejected (Decision 2) | a synthesized typedef in the output |
| packed dims after a type name in a port, a net, a parameter or localparam type, a function return type or argument, a function-local declaration | parse error: those productions take a bare type name only. Legal per A.2.2.1, loud, never a silent drop | grammar |
| a select into a struct member with more than one packed dim (`s.f[1]`, `f` a `byte_t [1:0]`) | rejected by StructLowering (ADR-0011): the member is accessible whole | StructLowering select folding |

## 6. Tests

- `test_module_flattener`: `tdef_bits0` (vector, atom, parameter-sized,
  array typedef, enum, package struct imported and scoped, chained packed
  alias, localparam, size cast, declaration range, shadowing argument);
  `bits_shadow_header0` (a port, a body variable and a for-header variable
  named like a wildcard-imported typedef);
  `tdef_packed0` (`byte_t [5:0]`, a chain, an enum base, element selects);
  `tdef_packed1` (the other positions the grammar admits: a struct member
  and `$bits` through it, packed with unpacked dims, a type parameter, a
  `var` declaration through a package chain, a parameter-sized element, an
  enum element, a generate-local alias);
  `tdef_err_bits_query0`, `tdef_err_packed_atom0`, `tdef_err_packed_signed0`
  pin the messages above.
