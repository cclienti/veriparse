# `veriflat` — Hierarchy Flattener

`veriflat` takes a Verilog or SystemVerilog design and flattens the module
hierarchy into a single self-contained module. Along the way it resolves the
constructs that parameterize a design — parameters, `localparam`s, enums,
typedefs, packed structs, generate blocks, constant functions — so the output
is plain, widely-supported RTL: functionally equivalent to the input, valid,
human-readable, and free of hierarchy.

Two use cases drive it:

- **IP delivery**: flatten (then obfuscate with
  [`veriobf`](veriobf.md)) a design so it can be shipped as one functional,
  simulatable file that is hard to reverse-engineer.
- **RTL elaboration / retargeting**: unroll and constant-fold complex ROM or
  LUT initialization (Verilog functions, generate loops) into constructs that
  FPGA toolchains with limited synthesis support accept.

## Command-line reference

```
Usage: veriflat [options] verilog-file [verilog-file ...]

options:
  -h [ --help ]              Produce help message
  -v [ --version ]           Show the version and exit
  -o [ --output ] arg        output
  -t [ --top-module ] arg    top-module
  -p [ --param-map ] arg     YAML parameter map
  -e [ --deadcode-end ]      Remove deadcode after flatten pass
  -d [ --deadcode-during ]   Remove deadcode during flatten pass
  --fsm                      Compile (* veriparse_fsm *) processes into explicit
                             machines, each instance at its own parameters
                             (ADR-0014)
  --fsm-merge                With --fsm, merge the equivalent states of each
                             machine
  --fsm-state-attribute arg  With --fsm, put an attribute on the state
                             registers, such as fsm_encoding = "none"
  --suffix arg               Append to the emitted module's name, so the output
                             can sit beside its source in one testbench
  --sv                       Enable SystemVerilog mode
  -I [ --include-dir ] arg   Add directory to `include search path (repeatable)
  -D [ --define ] arg        Predefine a macro as NAME or NAME=BODY (repeatable)
  -U [ --undef ] arg         Cancel a predefine NAME (repeatable)
  -s [ --seed ] arg (=0)     Seed value
  --max-unroll-iterations arg (=100000)
                             Leave a loop of more iterations as written, with
                             a warning
  --log arg                  Log to FILE instead of stderr
```

Preprocessing (`` `include ``, `` `define ``) is built in — pass the source
files and any `-I`/`-D` flags directly. `--sv` switches the parser to
SystemVerilog (IEEE 1800-2017 keywords and constructs); without it the input
is parsed as Verilog (IEEE 1364-2005). The `--seed` value makes the generated
unique names reproducible from run to run.

`--max-unroll-iterations` bounds the loops the flattener unrolls: a loop
that takes more iterations is left as written and a
warning names it. The bound keeps a loop that never ends from running the
tool out of memory; raise it for a design that really unrolls a longer loop
(a 131072-entry memory, say). A loop that comes back to a state it was in
never ends and is left as written whatever the bound. The value is at least
1.

## Exit status

`veriflat` exits 0 when it wrote the flattened module to `-o`, 1 when that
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

## Parameter map

`-p` controls **partial parameter inlining**: which top-module parameters are
kept as parameters and which are folded as constants. The argument is a YAML
map:

| Map | Meaning |
|---|---|
| `{}` | inline all parameters (fully flatten) — the default |
| `{PARAM_A:}` | keep `PARAM_A` as a module parameter, inline all others |
| `'{PARAM_A: null, PARAM_B: null}'` | keep `PARAM_A` and `PARAM_B`, inline all others |
| `{PARAM_A: 42}` | override `PARAM_A` with value 42, inline all others |

**Example:**

```sh
# Flatten, keeping FIFO_WIDTH as a parameter
veriflat -p '{FIFO_WIDTH:}' --seed 0 --top-module top -I src/ src/top.v src/sub.v --output top_flat.v
```

## What flattening involves

For each module, `veriflat` runs the resolution pipeline (see
[passes.md](passes.md), `ResolveModule`): I/O normalization, parameter and
`localparam` inlining, enum/typedef/struct lowering, constant folding, loop
unrolling, branch selection, generate resolution, and instance
normalization. Then the flattener binds each instance into its parent —
uniquifying names, elevating scoped declarations, splitting instance
arrays — until a single module remains.

Dead-code elimination is optional: `-d` prunes unused logic while
flattening (keeps intermediate results small), `-e` prunes once at the end.

## `--fsm` — compile marked processes while flattening

With `--fsm`, the flattener enables [`verilower`](verilower.md)'s
imperative-FSM elaboration (ADR-0014) inside its per-instance resolution.
Since every instance is resolved with **its own parameters** before
inlining, this compiles the one shape a per-module `verilower` run cannot:
a marked module instantiated several times with different parameter
overrides.

```systemverilog
pulse_ctr #(.N(3)) u_fast (...);   // both instances of a
pulse_ctr #(.N(6)) u_slow (...);   // (* veriparse_fsm *) marked module
```

```sh
veriflat --sv --fsm -t top -o top_flat.sv top.sv
```

Each instance's machine is compiled at its own `N` — separately sized
countdowns, states, and encodings — and the flattening uniquifies the
generated names (`u_fast___fsm_state`, `u_slow___fsm_state`) like any
other declaration. The synthesizable-subset check keeps its input verdict under
`--fsm` (its current rules are mode-independent, and the marked
process's edge waits pass it) and runs again on the flattened output,
as in `verilower` — so what the lowering emitted is vetted too. A
marked module the top never instantiates is not compiled, and a
warning names the run that would compile it. `--fsm-merge` folds the
equivalent states of each machine, as in
[`verilower`](verilower.md#merging-equivalent-states----fsm-merge), and
`--fsm-state-attribute` puts a [synthesis attribute](verilower.md#encodings)
on their state registers; both are errors without `--fsm`.

Without `--fsm`, a marked design still flattens: the processes pass
through as-is with their attributes intact — so a downstream `verilower`
run per module still works — and an info note names the flag. The
`--suffix` option renames the emitted module (as in `verilower`) so a
flattened machine can sit beside its behavioural source in one
differential testbench.

## SystemVerilog example: generate-loop flattening

A parametric N-bit register where each bit is handled by a dedicated
`always_ff` block inside a `generate` loop:

```systemverilog
module nbit_reg
  #(parameter int N = 4)
  (input  logic         clk,
   input  logic         rst_n,
   input  logic [N-1:0] d,
   output logic [N-1:0] q);

  genvar i;
  generate
    for (i = 0; i < N; i = i + 1) begin : gen_bit
      always_ff @(posedge clk or negedge rst_n) begin
        if (!rst_n)
          q[i] <= 1'b0;
        else
          q[i] <= d[i];
      end
    end
  endgenerate

endmodule
```

Flatten with `veriflat` (inlines `N=4` by default):

```sh
veriflat --sv -t nbit_reg -o nbit_reg_flat.sv nbit_reg.sv
```

Result — the generate loop is unrolled into four independent `always_ff`
blocks:

```systemverilog
module nbit_reg (input logic clk,
                 input logic rst_n,
                 input logic [3:0] d,
                 output logic [3:0] q);

  genvar i;

  always_ff @(posedge clk or negedge rst_n) begin
    if(!rst_n) q[0] <= 1'b0;
    else       q[0] <= d[0];
  end

  always_ff @(posedge clk or negedge rst_n) begin
    if(!rst_n) q[1] <= 1'b0;
    else       q[1] <= d[1];
  end

  always_ff @(posedge clk or negedge rst_n) begin
    if(!rst_n) q[2] <= 1'b0;
    else       q[2] <= d[2];
  end

  always_ff @(posedge clk or negedge rst_n) begin
    if(!rst_n) q[3] <= 1'b0;
    else       q[3] <= d[3];
  end

endmodule
```

AST before flattening (with generate loop):

![AST before flattening](images/nbit_reg_ast_before.svg)

AST after flattening (unrolled):

![AST after flattening](images/nbit_reg_ast_after.svg)

## Supported input subset

The parser and passes support a significant subset of *synthesizable*
Verilog (IEEE 1364-2005) and SystemVerilog (IEEE 1800-2017): generate
blocks, `always_ff`/`always_comb`/`always_latch`, loops and their jumps,
`logic` and 2/4-state
integer types, packages and `import`, interfaces with modports, packed
structs/unions, enums, typedefs, type parameters, and casts. Design
decisions and their exact boundaries are recorded per feature in the
`docs/adr-*.md` series; the pass-by-pass reference is
[passes.md](passes.md). Constructs outside the supported subset are
rejected with a diagnostic naming the source line, never silently dropped.
