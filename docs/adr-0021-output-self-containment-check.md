# ADR-0021 — Output self-containment check (`OutputCheck`)

- **Status**: Implemented (2026-12-05: `Analysis::OutputCheck`, wired into
  `veriflat` before the generator; tests).
- **Date**: 2026-12-05
- **Scope**: `veriflat`. An analysis pass over the flattened module; it
  mutates nothing. `verilower`, `veriobf` and `veridump` are unchanged.
- **Normative reference**: IEEE 1800-2017 §6.24.1 (cast size), §7.4 (array
  dimensions), §23.6 (hierarchical names), §23.9 (scope rules), §27.3
  (generate regions), checked against `docs/1800-2017.pdf` (2026-12-05).
- **Related**: ADR-0006 §6 (unresolved names are warnings on the input),
  ADR-0007 (`SynthesizableCheck`, the input-side check), ADR-0009, ADR-0020.

## 1. Problem

Each transformation pass states a post-condition: no typedef is left, every
parameter is substituted, every hierarchical name is resolved. Nothing
checked them on the result. When a pass left something behind, `veriflat`
exited 0 and wrote a file that the next tool rejected, or worse, accepted
with a different meaning.

Flattening two real designs (a TCP and a UDP endpoint) and the project's own
test corpus found seven such cases, all with exit status 0 (§6). The text
`veriflat` wrote did not compile.

## 2. Decision — check the result, fail the run

`Analysis::OutputCheck::check(module)` runs last in `veriflat`, after
`WireSplit` and before the generator. A violation is logged against the
source line it comes from; the run fails and **no output file is written**.

Four rules:

| Rule | Violation message |
|---|---|
| Every identifier, function call and task call binds to a declaration visible from where it is written (§23.9) | `'X' is not declared in the output` |
| No typedef, type name, type parameter, import or package-scoped name is left: packages and typedefs are inlined before this point (ADR-0004, ADR-0009) | `typedef 'X' is left in the output`, `type name 'X' is left in the output`, `'p::X' is still package-scoped in the output`, … |
| The size of a size cast (§6.24.1) and the bounds of a dimension (§7.4) read constants only | `'X' is not a constant, in a cast size or a dimension` |
| A block name is declared once in its scope (§3.13). Checked among the items of a module and among the statements of one block, the two places a pass can copy a block | `block 'X' is declared twice in one scope of the output` |

## 3. Name binding

The check keeps its own lexical scope stack. It is deliberately independent
of `NameResolution` (ADR-0006), which rewrites the tree as it resolves: a
check that shares the resolver's code shares its blind spots.

| Scope | Binds |
|---|---|
| module / interface | parameters, ports (ANSI and non-ANSI), body declarations, the items of an inline enum, functions, tasks, genvars |
| function / task | its own name (the implicit return variable), arguments (ANSI and non-ANSI), local declarations |
| `begin`/`end`, `fork`/`join` | local declarations |
| `for` loop | the variable its header declares (ADR-0024) |

**Loop variables.** A loop records the variable its header declares
(`for (int i = 0; …)`, ADR-0024), and the check binds it inside the loop. A
loop over any other variable needs a declaration around it, like any name.

**Paths through named blocks.** A hierarchical name is bound from its first
label; when that label and the following ones name blocks, each step must
be declared by the block before it (ADR-0025):
`'gone' is not declared in block 'blk' of the output`.

A generate region and an attribute list (`(* … *)`) are not scopes: what
they hold binds in the enclosing scope (§27.3).

**Hierarchical names** bind from their first label. Named blocks and
instance names anywhere in the module are bound in the module scope. This
over-approximates §23.6 (a name is accepted from places where it is not
strictly visible) and never rejects a legal reference. The rest of the path
is not followed.

**Constants.** A parameter, genvar or enum item is a constant; a function call is taken as a constant function call when its
arguments are constants; the arguments of a system function are not
constrained, since a query such as `$bits(v)` is constant whatever `v` is.

## 4. Consequences

- A flattened module that names something undeclared no longer produces a
  file. This includes an *input* that already did (a call to a task that
  does not exist): ADR-0006 §6 keeps such a name as a warning on the input,
  and this check makes it an error on the output, where no downstream tool
  could accept it either.
- Attribute values are not checked: they are not references.
- The emitted text is not re-parsed. A generator defect that prints valid
  trees as invalid text (§6, last row) is outside this check.

## 5. Alternatives rejected

- **Reuse `NameResolution` in a check mode.** Its walk is tied to re-tagging
  and to the input's shape (packages, interfaces, deferred nodes), and its
  policy for an unbound name is a warning. A separate, small walker over
  the much simpler flattened shape is easier to keep correct.
- **Warn instead of fail.** The defects of §6 all came with exit status 0;
  a warning among thousands of log lines changes nothing for a Makefile.
- **Check after each pass.** Intermediate trees legitimately hold what the
  final one must not (typedefs before `TypedefInliner`). One check on the
  result covers every pass, including ones added later.

## 6. Defects the check exposed (2026-12-05)

Found by running the check over the two endpoint designs and over every
single-module test source of the repository (783 designs; 589 flatten and
pass). The ones marked fixed are closed by ADR-0022; the others are open
and now fail loudly.

| Defect | Seen in |
|---|---|
| a `localparam` declared in the parameter port list (`#(parameter int A, localparam int B = A*2)`) is dropped without being substituted — **fixed** | TCP/UDP endpoints (`axi_stream_upsizer`, `axi_stream_eth_parser`) |
| when a child port, once prefixed (`u` + `clear`), collides with a parent signal (`u_clear`), the rename is applied as a text prefix and mangles a sibling name (`clear_done` → `u_clear_<id>_done`) — **fixed** | TCP endpoint (`tcp_connection_fsm`) |
| a hierarchical reference to a sibling generate block (`SCOPE_1.x`) is rewritten to a name that is never declared | `scope3.v` |
| `disable <block>` survives after the named loop block is unrolled away | `disable0.v` |
| ranged enum items (`{PER_V[3]}`) are not inlined | `package_inliner_enum_ranged.sv` |
| a hierarchical reference into a child (`u1.v`) is rewritten while the child's declaration is dropped | `fsm_task_hier0.sv` |
| an empty `begin end` under a case item is printed as a bare `default:` — invalid text from a valid tree, not seen by this check (§4) — **fixed** | TCP/UDP endpoints (generator) |
| a kept `for (int i = 0; …)` loop loses the declaration of `i` — **fixed** (ADR-0024) | any loop over a non-constant bound |

Two more gaps stopped the endpoint designs before flattening, with an error
already: a null statement as a case item (`default: ;`) did not parse, and
an attribute on a declaration in a module that has instances failed with
`'X' already defined`. Both are fixed by ADR-0022.

## 7. Tests

- `test_output_check`: `output_check_ok0` (every binding form of §3 in one
  accepted module), `output_check_undeclared0`, `output_check_type0`,
  `output_check_const0`, `output_check_path0` (one fixture per rule,
  violations counted), `output_check_loop0` (a kept header-declared loop is
  accepted), `output_check_module_root0` (a path from the module name),
  `output_check_block_twice0`.
- `test_veriflat_output_check` (CLI): non-zero exit, the reason in the log,
  no output file.
