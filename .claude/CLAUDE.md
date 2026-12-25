# CLAUDE.md

Guidance for working in **Veriparse** — a source-to-source transformation toolkit
for synthesizable Verilog / SystemVerilog (flattening, parameter inlining, dead-code
elimination, loop unrolling, obfuscation). C++17 library (`veriparse_static`) plus the
`veriflat` / `veridump` / `veriobf` CLI tools.

## Build & test (always via the Makefile / conda env)

The dev environment is a local conda env at `build/env`; never invoke `cmake`/`ctest`
directly without it. Wrappers run through `micromamba run`:

```sh
make dev-env     # create build/env (one-time; reads conda/recipe-release/meta.yaml)
make dev-cmake   # configure Ninja build in build/ (RelWithDebInfo, mold linker)
make dev-build   # build lib + tools + tests
make dev-test                       # ctest -L unittest  (default)
make dev-test CTEST_LABELS=cosim    # or: make dev-test-cosim  (Verilator)
```

- Tests are labeled `unittest` (GoogleTest) and `cosim` (Verilator-built model).
- `ctest` needs `VERIPARSE_SOURCE_ROOT` set — `make dev-test` does this; if running
  `ctest` by hand from `build/`, export it yourself.
- Single cosim binary: `./build/apps/veriparse/test_cosim_<name>` (supports `--gtest_filter`).
- Windows uses `dev.ps1` (same `meta.yaml` as source of truth); don't edit one without the other.
- Simulation is Verilator only (no iverilog). It is 2-state, so lock behavior that
  depends on X with a structural golden test.
- Vivado is the synthesis reference for lowered output; a refusal by Yosys alone is
  not a bug to work around.

### Resource limits — half the cores, one heavy job at a time

A full-parallel build has exhausted the memory of the machine and frozen it.

- **Use at most half of the cores** (`N = nproc / 2`) to build or test.
  `make dev-build` lets Ninja take every core, so build first with an explicit
  job count, then test (the build step of `make dev-test` is then a no-op):

  ```sh
  micromamba run -p build/env cmake --build build -j N
  make dev-test CTEST_PARALLEL_LEVEL=N
  ```

- **Never run memory-heavy jobs in parallel**: one build at a time, and no
  build beside a test run, a cosim (Verilator compiles C++), a Vivado run, a
  random-design campaign or a second build in another worktree or agent. Run
  them one after the other, and check that no earlier one is still running
  before starting the next (a command moved to the background keeps running).

## Code generation — the AST is generated

AST node classes, the YAML/dot generators, the importers, and their tests are
**generated** from `lib/tools/ASTGen/verilog_ast.yaml`. Do not hand-edit generated
files under the `AST_GEN_PATHS` (see Makefile). Instead edit the yaml/templates, then:

```sh
make ast-gen     # regenerate (clang-format on by default)
make ast-check   # CI guard: fails if committed generated AST is stale vs the yaml
```

Commit the regenerated files together with the yaml change.

## Layout

- `lib/src/parser/` — Flex/Bison Verilog + SystemVerilog grammar.
- `lib/src/passes/` — transformation & analysis passes (see `docs/passes.md`).
- `lib/src/AST/`, `lib/src/generators/`, `lib/src/importers/` — **generated**.
- `apps/veriparse/{veriflat,veriobf}/` — CLI tools; `apps/.../test/` integration tests.
- `docs/` — ADRs and design specs (see below).

## Style

- C++17. `clang-format` is enforced by `scripts/pre-commit` (`make install-hooks`).
  Match surrounding code; run `clang-format -i <file>` before committing `.cpp`/`.hpp`.
- Comments describe code intent only — never reference the dev workflow, review process,
  `make dev-test`, `VERIPARSE_SOURCE_ROOT`, or similar meta.
- Diagnostics (log messages, CLI help) never cite an ADR: say what is wrong and how
  to fix it. IEEE clauses may be cited; the ADR reference goes in the code comment.

## Specs & ADRs — the standard is the source of truth

Design decisions live in `docs/` as numbered ADRs (`adr-NNNN-*.md`) plus design notes
(e.g. `passes.md`, the passes reference). Browse `docs/` for the current set before
starting work that touches types, interfaces, parser resolution, or packages — and add a
new ADR rather than reworking a decision silently.

The ADR and its implementation go on one branch and in one PR, the ADR as the first
commit. Ask before any deviation from an accepted ADR.

Normative references, pinned by parse mode (clause/annex numbers shift between editions):
- SystemVerilog → **IEEE 1800-2017** (`docs/1800-2017.pdf`)
- Verilog → **IEEE 1364-2005** (`docs/verilog-std-1364-2005.pdf`)

At the slightest doubt about what is legal, defer to the standard (both Annex A BNF and
the clause prose), never to memory or an existing comment.

The one exception is a feature or convention the standard does not allow but the common
tools accept alike (Verilator, Yosys, the commercial simulators and synthesizers) and
real designs rely on. Follow the tools there, and record it: name the construct, the
clause it departs from and the tools that accept it, in the ADR and in a comment at the
place that implements it. A habit of a single tool is not a convention.

## Take altitude before fixing or adding

The code base is large: a local patch at the place a bug shows usually leaves
its siblings in. Before writing a fix or a feature:

- **Find the root cause and its class.** Ask which pass loses the information,
  and which other constructs go through the same path. Fix the class, not the
  one reproduction. Prefer recording a fact where it is known over re-deriving
  it later from the shape of a name or a tree.
- **Follow the standard, not the reproduction.** Read the clause and the
  Annex A rule first; the fix must be right for every form they allow, or
  refuse the others with a clear error. A convention the common tools
  share is the only reason to depart from it (see "Specs & ADRs").
- **Never trade a clear error for a silent wrong output.** When a case cannot
  be handled, reject it with a message that names the construct, and list it
  in the ADR's "Not covered" table.
- **Just translate.** Accept what simulates the same once lowered, and warn on
  what looks like a mistake of the source. The rest is the synthesizer's job;
  do not shape the tool around code that is easy to write correctly.
- **Never infer anything from the name of a signal.** A name is not a fact: the
  reset, its active level or any other role comes from an attribute
  (`(* veriparse_reset_level = 0 *)`) or from the language, never from a list of
  usual names or a suffix such as `_n`.
- **Check the neighbours.** A change in one pass is tested through the whole
  pipeline (`veriflat` on a real design, `OutputCheck`), not only through the
  pass's own unit test.
- **Test with the fix.** Every fix comes with a test that fails without it.
- Rare corners may stay open: say so, and record them in the ADR rather than
  growing the design for them.

## User documentation — keep it balanced

A feature just developed gets the same weight in the user docs (`README.md`,
`docs/veriflat.md`, `docs/verilower.md`, …) as the constructs around it:

- One table row or list item, in the style and length of its neighbours.
- No implementation detail (how a pass rewrites it), no clause notes, no
  extra asides in other sections: the mechanics belong in the ADR, and in
  `docs/passes.md` only as a short phrase.
- Keep the line breaks of the paragraphs you touch, so the diff shows only
  the words that changed.
- Reread the doc diff against `master` before committing, and cut what a
  reader of the neighbouring entries would not expect at that level.

## Commits

Commit locally; push only when explicitly asked, each time.

Commit messages **must follow [Conventional Commits](https://www.conventionalcommits.org/)**:
`type(scope): summary` (`feat`, `fix`, `refactor`, `test`, `docs`, `revert`, …; scope =
`parser`, `passes`, `veriflat`, `scanner`, `ast`, `generators`, …; `!` after the scope for
breaking changes). Keep the summary imperative and under ~72 chars.

Two rules for every commit:

1. **No `Co-Authored-By: Claude` / "Generated with Claude Code" trailers, and no
   `claude.ai/code` session URLs** — not in commit messages, not in PR bodies — even when
   the tooling suggests appending them. Instead put just the model name/version on its
   own line, e.g. `Model: claude-opus-4-8`.
2. **Reference the relevant ADR or spec at the end of the message body** (not in the
   subject line), citing the ADR by its `docs/` filename, and cite the IEEE clause when
   the change implements a specific rule. Use a dedicated trailer, e.g.
   `Refs: docs/adr-0001-type-declaration-split.md §3.6` or `Refs: IEEE 1800-2017 §26.3`.

Example:

```
feat(passes): enforce package compilation order in run_units

PackageInliner now resolves compilation units in declaration order so
forward references across $unit imports fail loudly instead of silently
binding to a later definition.

Refs: ADR-0001 §3.6, IEEE 1800-2017 §26.3
Model: claude-opus-4-8
```
