# `veridump` — AST Dumper

`veridump` parses a Verilog or SystemVerilog file and dumps its abstract
syntax tree in **YAML** or **Graphviz DOT** format. It is the fastest way to
see exactly what the parser understood — for debugging a construct, scripting
over a design's structure, or rendering the tree for documentation.

The YAML output round-trips: the library's YAML importer rebuilds the same
AST from it, so a dump can serve as a golden reference in tests or as an
exchange format between tools.

## Command-line reference

```
Usage: veridump [options] verilog-file [verilog-file ...]

options:
  -h [ --help ]                Produce help message
  -v [ --version ]             Show the version and exit
  -o [ --output ] arg          Output file
  -f [ --format ] arg (=yaml)  Output format: yaml or dot
  --sv                         Enable SystemVerilog mode
  -I [ --include-dir ] arg     Add directory to `include search path (repeatable)
  -D [ --define ] arg          Predefine a macro as NAME or NAME=BODY (repeatable)
  -U [ --undef ] arg           Cancel a predefine NAME (repeatable)
  --log arg                    Log to FILE instead of stderr
```

Preprocessing is built in (`-I`, `-D`, `-U`); `--sv` selects the
SystemVerilog grammar.

## Exit status

`veridump` exits 0 when it wrote the dump (YAML or dot) to `-o`, 1 when that
file cannot be written, and non-zero on any other failure.

A design the tool cannot read fails the run with exit 1 and no output: a
preprocessing error (an `` `include `` file that does not exist, a misplaced
`` `else ``, a malformed `` `define ``) or a lexer error (a character no rule
matches, an invalid `` `timescale ``). Each is reported with its file and
line; preprocessing goes on past an error, so one run reports them all.

A `--log` file that cannot be opened is an error too: the tool reports it on
stderr and exits 1 before doing any work.

Before writing, the tool checks that every output file can be opened for
writing, without truncating any, and that no two outputs are the same file.
If not — a directory does not exist, a file is read-only — the tool reports
why and exits 1, and no file is touched: an existing one keeps its content
and its date. The files are then written in place, so a symbolic link is
followed and an existing file keeps its permissions and links. A stream — a
named pipe, or `/dev/stdout` whatever it is redirected to — is opened once
and appended to. If a write fails part way (a full disk), the tool exits 1
and discards the files it wrote or created rather than leave them
incomplete: it deletes them, or empties one that other hard links share.

## Examples

```sh
# Dump AST as YAML
veridump --sv -f yaml -o design.yaml design.sv

# Dump AST as DOT and render with graphviz
veridump --sv -f dot -o design.dot design.sv
dot -Tsvg design.dot -o design.svg
```

A rendered example (the `nbit_reg` module from the
[`veriflat` documentation](veriflat.md)):

![AST example](images/nbit_reg_ast_before.svg)

## Notes

- Every node carries its source `filename` and `line`, so a YAML dump can be
  grepped to locate constructs in large designs.
- The AST node set is generated from
  `lib/tools/ASTGen/verilog_ast.yaml` — that file is the authoritative
  reference for node types and their attributes.
