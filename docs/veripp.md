# `veripp` — Verilog Preprocessor

`veripp` runs the Verilog/SystemVerilog preprocessor alone: it expands
`` `include `` and `` `define `` macros, honours `` `ifdef ``/`` `ifndef ``
conditionals, and writes the resulting single compilation unit. All other
veriparse tools embed the same preprocessor, so `veripp` exists for
inspection and pipelines: seeing exactly what the parser will consume, or
feeding a preprocessed file to an external tool.

The output keeps the source line numbers, so that a tool reading it reports
errors at their source line. A line that a directive consumes (`` `define ``,
`` `undef ``) or that an inactive `` `ifdef `` branch skips is left blank. An
`` `include `` is framed by `` `line `` markers (§22.12), and so are the
lines a multi-line macro expansion adds or a macro call spread over several
lines removes: a marker at the next source line restores the numbering.

## Command-line reference

```
Usage: veripp [options] verilog-file [verilog-file ...]

options:
  -h [ --help ]             Produce help message
  -v [ --version ]          Show the version and exit
  -o [ --output ] arg       Output file (default: stdout)
  -I [ --include-dir ] arg  Add directory to `include search path (repeatable)
  -D [ --define ] arg       Predefine a macro as NAME or NAME=BODY (repeatable)
  -U [ --undef ] arg        Cancel a predefine NAME (repeatable)
  --sv                      Enable SystemVerilog mode
  --log arg                 Log to FILE instead of stderr
```

## Verilog mode

Without `--sv`, the preprocessor follows IEEE 1364-2005, but still
processes these IEEE 1800-2017 constructs, each with a warning:

- the macro body escapes `` `" ``, `` `\`" `` and ` `` ` (§22.5.1),
  warned once per macro definition that uses them. iverilog accepts them
  in every mode too;
- `` `__FILE__ `` and `` `__LINE__ `` (§22.13);
- `` `undefineall `` (§22.5.3).

A default value for a macro argument (§22.5.1) is reported as an error,
and that `` `define `` is skipped.

## Exit status

`veripp` exits 0 when preprocessing succeeded and its output was written, and
non-zero otherwise. Without `-o` the output streams to stdout as it is
produced, and a failed write to it exits 1. A `--log` file that cannot be
opened is an error too: the tool reports it on stderr and exits 1 before
doing any work.

A preprocessing error (an `` `include `` file that does not exist, a
misplaced `` `else ``, a malformed `` `define ``) is reported with its file and
line and makes the run exit 1. Preprocessing goes on past an error, so one run
reports them all; without `-o`, the text already streamed stays on stdout.

With `-o`, the file is written only by a successful run:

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

## Example

```sh
# Expand includes and macros, with BOARD defined, and inspect the result
veripp -I rtl/include -D BOARD=de10 rtl/top.sv -o top_pp.sv
```
