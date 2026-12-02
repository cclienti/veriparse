# `veriobf` — Verilog Obfuscator

`veriobf` renames all internal identifiers of a design — signals, instances,
blocks, functions — to meaningless random or hashed names, while leaving the
module's external interface (name, ports, kept parameters) intact. The output
remains valid, simulatable, synthesizable RTL; it is simply much harder to
read.

It is designed to run on a **flattened** design (see
[`veriflat`](veriflat.md)): flattening first removes the hierarchy and
internal module names, so obfuscation then leaves nothing meaningful behind.
The typical IP-delivery pipeline is `veriflat` → `veriobf`.

## Command-line reference

```
Usage: veriobf [options] verilog-file

options:
  -h [ --help ]                 Produce help message
  -v [ --version ]              Show the version and exit
  -o [ --output ] arg           Output file
  -l [ --id-length ] arg (=16)  Maximum length of obfuscated identifiers
  -a [ --hash ]                 Use hashed identifiers instead of random ones
  --sv                          Enable SystemVerilog mode
  -I [ --include-dir ] arg      Add directory to `include search path (repeatable)
  -D [ --define ] arg           Predefine a macro as NAME or NAME=BODY (repeatable)
  -U [ --undef ] arg            Cancel a predefine NAME (repeatable)
  -s [ --seed ] arg (=0)        Seed value
  --log arg                     Log to FILE instead of stderr
```

- `--id-length` bounds the length of the generated identifiers.
- `--hash` derives each new name deterministically from the original by
  hashing, instead of drawing random names — useful when separate files must
  agree on the renaming.
- `--seed` makes the random naming reproducible: the same seed on the same
  input yields the same output.

## Exit status

`veriobf` exits 0 when it wrote the obfuscated design to `-o`, 1 when that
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

## Example

```sh
# Flatten, then obfuscate
veriflat --seed 0 -t top -o top_flat.v src/top.v src/sub.v
veriobf --id-length 16 --seed 0 top_flat.v --output top_obf.v
```

## Notes

- Port names and the top module name are preserved — they are the design's
  contract with the outside.
- The license of the output is the license of the *input*: obfuscating a
  proprietary design does not change its licensing (see the note on
  generated output in the top-level README).
