# ADR-0017 — Generate constructs outside a generate region

- **Status**: Implemented (2026-11-28: grammar, tests).
- **Date**: 2026-11-28
- **Scope**: the Verilog/SystemVerilog parser, so every tool.
- **Normative reference** — IEEE 1800-2017 §27.3 and Annex A.1.4
  (`module_common_item` lists `loop_generate_construct` and
  `conditional_generate_construct` directly), A.1.6 for interfaces;
  checked against `docs/1800-2017.pdf` (2026-11-28). IEEE 1364-2005 made
  the region optional in Verilog too; that edition is not in `docs/`, and
  its clause was not checked against it.

## 1. Problem

The grammar accepted a generate `if`, `case` or `for` only between
`generate` and `endgenerate`. §27.3: "Use of generate regions is
optional. There is no semantic difference in the module when a generate
region is used." Modern SystemVerilog usually leaves the region out, so
the parser refused legal designs with a syntax error at the construct's
keyword: three of the 67 verilog-ip projects (`crc32` and the two FCS
modules built on it) failed on `for (genvar i = 0; i < 32; i++) begin`.

## 2. Decision — the construct gets a region of its own

`item` (the module, interface and package body item) accepts
`generate_if`, `generate_case` and `generate_for`, and wraps each in a
`GenerateStatement` at the construct's location, exactly as if it had
been written inside `generate … endgenerate`. Each construct gets its own
region; adjacent ones are not merged.

Every pass already handles a construct inside a `GenerateStatement`, and
§27.3 gives the region no semantic weight, so no pass changes: the AST of
a construct written without a region is the AST of the same construct
written in one, which the tests check by rendering both.

The generator therefore writes `generate … endgenerate` around a
construct whose source had none. That is the same design (§27.3), and the
generator already normalizes spacing and other layout.

## 3. Alternatives rejected

- **Put the construct directly among the module items.** Matches the
  source text, but `IfStatement`, `CaseStatement` and `ForStatement` are
  also procedural statements; every pass that reads module items would
  have to learn to tell the two apart, for no semantic gain.
- **One region for a run of adjacent constructs.** Fewer nodes, but the
  boundary of a run is arbitrary (any other item ends it), and one region
  per construct is simpler to reason about.

## 4. Not covered

- The `label : begin` generate block form and the `end : label` suffix
  (A.1.4 `generate_block`); only `begin : label` is parsed, inside a
  region or not. Tracked by `KnownGap_Parser.DISABLED_label_before_begin`
  and `KnownGap_Parser.DISABLED_end_label`.
- Packages share the module item grammar, so they accept a generate
  construct, as they already accepted a generate region; A.1.11
  `package_item` allows neither. Rejecting both is left to a separate
  change, tracked by `KnownGap_Parser.DISABLED_generate_in_package`.

## 5. Tests

`lib/test/parser/test_verilog.cpp`, `VerilogParserGenerate.*`: a loop
with an inline genvar and `i++`, an if/else with an unbracketed branch,
and a case, each rendering the same with and without a region; the AST
shape (one `GenerateStatement` per construct, in source order, at the
construct's line); a loop in an interface. End to end, the three
verilog-ip projects that failed now flatten, the 45 that flattened give
the same output, and the flattened `crc32` matches the original over
200 000 random vectors.
