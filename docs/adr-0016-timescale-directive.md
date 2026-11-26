# ADR-0016 — `` `timescale `` carried on the design element

- **Status**: Implemented (2026-11-26: scanner capture, `` `resetall ``
  forwarding, the `timescale` property on `Module` and `Interface`, the
  Verilog generator, the interface pseudo-module, tests and goldens).
- **Date**: 2026-11-26
- **Scope**: every tool that rebuilds a design element from the AST —
  `verilower`, `veriflat`, `veriobf`, `veridump` and any library user of
  `VerilogGenerator`. The directive was read and dropped: the output of
  each one had no `` `timescale `` whatever its source said.
- **Normative reference** — IEEE 1800-2017 §22.7 (`` `timescale ``),
  §22.3 (`` `resetall ``), §3.14.2.2–3 (time units of design elements),
  §5.4 (comments), §3.12.1 (compilation units), checked against
  `docs/1800-2017.pdf` (2026-11-27). IEEE 1364-2005 §19.8 and §19.1 state
  the same rules in Verilog mode; that edition is not in `docs/`, and
  those clauses were not checked against it.

## 1. Problem

The scanner matched `` `timescale `` and discarded the rest of the line.
Nothing downstream knew the directive had been there, and the generator
wrote every module without one. Two measured consequences, on an RMII
transmitter lowered by `verilower` and simulated beside hand-written RTL:

- iverilog warns *timescale for rmii_mac_tx inherited from another file*:
  the lowered module takes whatever timescale the file compiled before it
  left in effect, so its time unit depends on the compile order.
- A module with `#` delays or `$time` in its body would change behaviour,
  not only warn. The FSMs `verilower` emits have no delays, which is why
  the bug surfaced as a warning first.

`` `default_nettype `` had the same capture problem and was solved
differently: the scanner keeps it, the parser stamps it on each `Module`
and `Interface`, and `DefaultResolution` (ADR-0012) resolves every
implicit net into an explicitly typed one, so the directive is redundant
in the output. `` `timescale `` cannot be resolved that way: it has no
form inside the design element to resolve into. It has to be written back.

## 2. Decision 1 — a property of the design element

`Module` and `Interface` gain a `timescale` string property
(`verilog_ast.yaml`), empty when no directive is in effect. The parser
stamps it beside `default_nettype` in the eight module and interface
productions. Because it is a node property:

- every pass keeps it — clones copy properties — with no pass touched,
  except `InterfaceElaboration`, the one pass that builds a `Module` from
  scratch (the interface pseudo-module), which copies it like it copies
  `default_nettype`;
- the YAML dump and goldens show it, and `is_equal` compares it;
- the generator emits it for every user of the library, not only for the
  tools that remember to.

## 3. Decision 2 — the value in effect at the element's keyword

The scanner keeps the directive in effect (`m_timescale`) and copies it
into `m_design_timescale` when it scans `module`, or `interface` in SV
mode. Reading `m_timescale` when the element is reduced instead would
stamp a directive written *inside* the body on the element it sits in,
where §22.7 makes it apply to the elements that follow.

The parser does not read that copy directly either. `endinterface` takes
an optional `: label`, so bison reads the token after it before it
reduces `interfacedef` — and scanning that token runs the next
element's directives and its `module` or `interface` keyword, which
overwrites the copy (and, through `` `resetall ``, `default_nettype`).
So the scanner snapshots both values into the element state when it
scans `endmodule` or `endinterface`, and the parser reads only that
snapshot. `endmodule` takes no label in this grammar and is reduced
without reading past it, but goes through the same snapshot.

`default_nettype` is the value at the end keyword. Neither point is
exact for it — the directive applies from where it appears, which can be
inside an element — and this ADR leaves that as it was.

## 4. Decision 3 — validated and normalized

The directive's tokens (split on whitespace and `/`; a trailing `//`
comment and any block comment are whitespace, §5.4) must form
`<1|10|100> <s|ms|us|ns|ps|fs> / <1|10|100> <s|ms|us|ns|ps|fs>`, a
magnitude and its unit either separate or fused (`1ns`); whitespace never
joins two tokens into one field, so `1 0 ns` and `1 n s` are refused.
Anything else is a lexer error, as an invalid `` `default_nettype `` value
is — on the last line of a file without a final newline too. The value is stored normalized —
`` `timescale 1ns/100ps `` becomes `1 ns / 100 ps` — so the output does
not depend on how the source spaced it.

That the precision be at least as fine as the unit — §22.7: "shall be
at least as precise as the time_unit argument" — is **not** checked: the
downstream simulator or synthesizer reports it with the source line.

## 5. Decision 4 — `` `resetall `` reaches the scanner

The preprocessor swallowed `` `resetall `` — correctly leaving its macro
table alone (§22.3), but the directive state lives in the main scanner,
which therefore never saw it: `` `resetall `` reset neither
`` `default_nettype `` nor anything else. The preprocessor now forwards
it, and the scanner returns `default_nettype` to `wire` and `timescale` to
empty. The preprocessor test that asserted the directive did not leak is
inverted; its macro-table half is unchanged.

## 6. Decision 5 — emission

`VerilogGenerator` writes `` `timescale <value> `` and a blank line
before each module and interface whose property is non-empty, and
nothing before one whose property is empty. An element emitted without
one follows what the previous file in a compile order left in effect,
exactly as its source did.

## 7. Consequences

- `verilower` and `veriobf` emit one element and so one directive, the
  source's. `veriflat` emits the flattened top, a clone of the top
  module, so the output carries the **top's** timescale: a submodule
  defined under another one is inlined under the top's. For the
  synthesizable subset, which has no delays, nothing changes; a
  submodule whose body depended on its own unit would need its delays
  rescaled, which flattening does not do.
- `veriflat` and `verilower` preprocess and parse each input file as its
  own compilation unit, so a directive never carries from one input file
  to the next there: a file without one yields elements without one.
  `veridump` preprocesses all its inputs into one stream — one
  compilation unit, the other use model §3.12.1 requires tools to offer —
  so a later file's elements take the directive an earlier file left in
  effect, as §22.2 says a directive does across "all files processed in
  the current compilation unit". `veriobf` takes a single input.
- Goldens of seven tests whose sources carry
  `` `timescale 1 ns / 100 ps `` gained the property; nothing else in
  them changed.

## 8. Alternatives rejected

- **Capture in the lexer, print in each tool.** No AST change and a
  far smaller diff, and enough for tools that emit one element. Rejected
  because the value then belongs to a file instead of an element — two
  modules under different directives in one file get the same one — and
  the library generator would still drop it, leaving every other tool
  and library user to thread it through by hand. `` `default_nettype ``
  already goes lexer → AST; this keeps the two directives on one path.
- **Keep the directive as written.** Rejected for the normalization of
  §4: equal timescales would render differently by source spacing.
- **Parse into unit and precision fields.** Nothing in veriparse
  computes with time; a structured value would add enum plumbing for no
  reader. Revisit if a pass ever rescales delays (§7).

## 9. Not covered

- SystemVerilog `timeunit` / `timeprecision` declarations: the grammar
  does not parse them.
- Packages, programs and checkers, which §3.14.2.2 also gives a time
  unit: only `Module` and `Interface` carry the property, as they alone
  carry `default_nettype`.
- The time precision versus unit check (§4).

## 10. Tests

`lib/test/parser/test_verilog.cpp`, `VerilogParserTimescale.*`:
normalization, trailing comment, one directive per module with none
before the first, a directive inside a body, `` `resetall `` resetting
both directives, an interface, three invalid forms, the generator
writing the directive before the module that carries one and nothing
before one that does not, interfaces followed by a `` `resetall ``, a
directive and a module or another interface (labelled or not), block
comments on the directive line, fields split by whitespace, and an
invalid directive at end of file. Mutation-tested: dropping the generator's
emission, the reset in `` `resetall ``, or the keyword-time copy each
fails a test. End to end, the RMII transmitter lowered by `verilower`
carries `` `timescale 1 ns / 100 ps ``, iverilog no longer warns, and
it lints clean under Verilator.
