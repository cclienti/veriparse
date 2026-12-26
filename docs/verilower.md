# `verilower` — Imperative FSM Elaboration

`verilower` compiles a **multi-cycle imperative process** — an `initial` block
that suspends on its own clock waits — into an explicit, synthesizable finite
state machine. The author writes sequential behaviour as a *program*: statements
run in order, `@(posedge clk)` marks each clock boundary, loops repeat work,
`break`/`continue` shape the control flow. The tool emits the `always_ff` /
`case` machine a designer would have written by hand — with the state register,
the encoding, the reset branch, and the state names derived from the source.

The behavioural input and the lowered output are validated against the **same
testbench**: the input form simulates as-is in any event-driven simulator that
supports timing controls (Verilator ≥ 5.050 with `--timing`, or any commercial
simulator), so equivalence can be established by differential cosimulation
rather than by trust.

The full design rationale — every decision, its alternatives, and the
equivalence argument — is **ADR-0014**
([adr-0014-implicit-fsm-elaboration.md](adr-0014-implicit-fsm-elaboration.md)).
This document is the user-facing reference: what to write, and what it
produces.

---

## Quick start

Input — a five-step accumulator, gated by a chip enable:

```systemverilog
module enable_line (input logic clk, input logic rst_n, input logic en,
                    output logic done, output logic [7:0] acc);

   (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
   initial begin
      done <= 1'b0;              // init segment = the reset values
      acc  <= 8'd0;
      @(posedge clk iff en);     // each wait ends a state
      acc <= 8'd1;
      @(posedge clk iff en);
      acc <= acc + 8'd2;
      @(posedge clk iff en);
      acc <= acc + 8'd5;
      @(posedge clk iff en);
      acc <= acc ^ 8'h0f;
      @(posedge clk iff en);
      done <= 1'b1;
   end
endmodule
```

Compile:

```sh
verilower --sv -t enable_line -o enable_line_fsm.sv enable_line.sv
```

Output — the machine, written the way a designer would:

```systemverilog
module enable_line (input wire logic clk,
                    input wire logic rst_n,
                    input wire logic en,
                    output logic done,
                    output logic [7:0] acc);

  localparam [2:0] __fsm_state_0 = 3'd0;
  localparam [2:0] __fsm_state_1 = 3'd1;
  localparam [2:0] __fsm_state_2 = 3'd2;
  localparam [2:0] __fsm_state_3 = 3'd3;
  localparam [2:0] __fsm_state_4 = 3'd4;
  localparam [2:0] __fsm_hold = 3'd5;
  logic [2:0] __fsm_state;

  always_ff @(posedge clk)
    if(!rst_n) begin
      done <= 1'b0;
      acc <= 8'd0;
      __fsm_state <= __fsm_state_0;
    end
    else
      if(en)
        case(__fsm_state)
          __fsm_state_0: begin
            acc <= 8'd1;
            __fsm_state <= __fsm_state_1;
          end
          __fsm_state_1: begin
            acc <= acc + 8'd2;
            __fsm_state <= __fsm_state_2;
          end
          __fsm_state_2: begin
            acc <= acc + 8'd5;
            __fsm_state <= __fsm_state_3;
          end
          __fsm_state_3: begin
            acc <= acc ^ 8'hf;
            __fsm_state <= __fsm_state_4;
          end
          __fsm_state_4: begin
            done <= 1'b1;
            __fsm_state <= __fsm_hold;
          end
          __fsm_hold: begin
          end
          default: begin
            __fsm_state <= __fsm_state_0;
          end
        endcase

endmodule
```

The attributes name the reset signal and its active level; the chip enable
(`en`), the state count, and the terminal hold state were all **inferred from
the source**. Other attributes select the encoding, the prefix and the reset
flavour ([Attribute reference](#attribute-reference)).

---

## Command-line reference

```
Usage: verilower [options] verilog-file [verilog-file ...]

options:
  -h [ --help ]             Produce help message
  -v [ --version ]          Show the version and exit
  -o [ --output ] arg       output
  -t [ --top-module ] arg   top-module
  -p [ --param-map ] arg    YAML parameter map for the top module: {N: 42}
                            overrides, {N:} keeps
  --suffix arg              Append to the emitted module's name, so the output
                            can sit beside its source in one testbench
  --sv                      Enable SystemVerilog mode
  -I [ --include-dir ] arg  Add directory to `include search path (repeatable)
  -D [ --define ] arg       Predefine a macro as NAME or NAME=BODY (repeatable)
  -U [ --undef ] arg        Cancel a predefine NAME (repeatable)
  -s [ --seed ] arg (=0)    Seed value
  --max-unroll-iterations arg (=100000)
                            Leave a loop of more iterations as written, with
                            a warning
  --log arg                 Log to FILE instead of stderr
  --state-map arg           Write the ADR-0014 state map (JSON) to FILE;
                            default <output>.fsm.json
  --fsm-dot arg             Write a graphviz view of the compiled machines to FILE
  --fsm-dot-values          Label the graphviz edges with the register updates too
  --fsm-merge               Merge the equivalent states of each machine
  --fsm-state-attribute arg Put an attribute on the state registers, such as
                            fsm_encoding = "none"
```

`verilower` runs the same design preamble as `veriflat` (preprocessing,
parameter/localparam inlining, enum/typedef/struct lowering, generate
resolution) before the FSM pass, and checks the *output* for
synthesizability. `--suffix` renames the emitted module (e.g.
`enable_line` → `enable_line_fsm`) so the behavioural source and the lowered
result can be instantiated side by side in one differential testbench.

The `-t` module is compiled at its **default parameterization**, overridden
per parameter by `--param-map` — the same YAML map as
[`veriflat`](veriflat.md):

```sh
# Fix the control structure at N=6, keep SEED a parameter of the output
verilower --sv -t param_line -p '{N: 6, SEED:}' -o param_line_fsm.sv param_line.sv
```

`{N: 42}` overrides the default and inlines; `{N:}` keeps `N` as a
parameter of the lowered module. Keeping works for parameters only the
**datapath** reads (a constant an action assigns, a width); a kept
parameter the machine's *structure* depends on — an unrolled loop bound, a
rolled countdown's size — is rejected loudly rather than compiled into a
silently different machine. A marked module instantiated elsewhere with
per-instance parameter overrides is reported, not silently compiled —
resolving each instantiation with its own parameters is the flattener's
job: run [`veriflat --fsm`](veriflat.md) (its "compile marked
processes while flattening" section), which compiles every marked
instantiation at its own parameterization.

---

## Exit status

`verilower` exits 0 when it wrote every file it was asked for (`-o`, the
state map, `--fsm-dot`), 1 when one of them cannot be written, and non-zero
on any other failure. The files of one run are checked together before any
is written, so a failure — say, `--state-map` in a missing directory —
leaves the previous `-o` file untouched rather than fresh beside a missing
state map. With `-o` naming a stream (`/dev/stdout`), the default state map
`<output>.fsm.json` has nowhere to go and is not written; pass `--state-map`
to get one.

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

## The input contract

A process is compiled if and only if it is marked:

```systemverilog
(* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
initial begin
   ...
end
```

- **`initial` only.** A perpetual machine is written `initial forever begin … end`;
  the statements *above* the loop are the one-time prologue that becomes the
  reset branch. A marked `always` is rejected with the one-line rewrite in the
  message (`always begin B end` ≡ `initial forever begin B end`, but `always`
  has no prologue region to take reset values from — ADR-0014 §15.1).
- **One clock, one edge.** Every wait in the process names the same
  `@(posedge clk)` (or `negedge`); mixing clocks or edges is an error.
- **Unmarked processes are untouched.** The pass is strictly opt-in;
  a design with no `(* veriparse_fsm *)` mark passes through unchanged.
- **Several marked processes** in one module each become their own machine,
  with distinct generated names (`__fsm…`, `__fsm2…`, …). Their register
  write sets must be disjoint — writing one register from two processes
  (or from a process and an `assign`/instance output) is a multi-driver
  error, checked structurally.

A marked process either compiles **exactly** or fails **loudly** with the
source line and the governing rule — there is no silent approximation
(the error catalogue is ADR-0014 §9).

---

## Supported constructs

| Construct | Produces |
|---|---|
| `@(posedge clk)` | a state boundary: statements between two consecutive waits become one state's action |
| `@(posedge clk iff en)` | the same boundary, plus a machine-wide chip enable folded around the `case` — every wait must carry the same `iff` condition |
| statements before the first wait (the *init segment*) | the reset branch: those `<=` right-hand sides are the reset values |
| `<=` to a module-level signal | a register, assigned in the state where the statement sits. The target may be a bit, part or indexed part select or an array element (`q[15:8] <= d`), emitted as written ([Select targets](#select-targets)) |
| `=` to a local variable (declared in-process) | a combinational temporary: a `wire` per assigned expression, substituted at its uses ([Blocking temporaries](#blocking-temporaries)) |
| `=` to a module-level variable | a decoded output: one `always_comb` arm per state over the state register ([Decoded outputs](#decoded-outputs--module-level-)) |
| `if` / `else` around waits | a control-flow fork: one transition per path, guarded by the condition's **entry value** |
| `case` around waits | the same fork, one guarded transition per item (`==` against each label); items must be x/z-free |
| bounded `for` / `repeat` / `while` | **unrolled** — each iteration contributes its own states; a `for` index declared in the module and read after the loop is a register holding the value the loop left |
| `(* veriparse_no_unroll *) repeat (N) …` | one rolled state group with an induced countdown register (`__fsm_cnt`); `N` may be non-constant, as a plain signal — it is captured at loop entry (IEEE 1800-2017 §12.7.2) |
| `(* veriparse_no_unroll *) for (i = …) …` | one rolled state group driving the author's own index register `i` (module-level, its declared type), honouring init/test/step |
| nested rolled loops | one countdown per nesting **depth** (`__fsm_cnt`, `__fsm_cnt2`, …), each re-initialised on entry; sequential loops at the same depth share their depth's register |
| `while (cond)` with a wait inside | a genuine back-edge: the loop's last state re-evaluates `cond` and re-enters or proceeds — `while (!start) @(posedge clk);` is the canonical wait-state |
| `do … while (cond);` with a wait inside | the same back-edge, tested after the body |
| `forever` / `while (1)` | a perpetual machine: the last state loops to the first in-loop state, and no hold state is emitted |
| `break` / `continue` | CFG edges: exit or re-enter the innermost loop, from any nesting of `if`/`case` |
| `begin : LABEL … end` | state names: `__fsm_LABEL`, nested labels composed outward-in (`__fsm_BIT_LOW`), ordinals when one label spans several states ([Naming](#naming-the-states)) |
| calls to **pure** functions | inlined combinational logic; purity is checked (only inputs read, only locals written, no static locals, callees pure) |
| calls to `task`s | inlined per call site as a labelled block ([Tasks](#tasks--reusable-multi-cycle-sub-sequences)) |
| pure system functions (`$clog2`, `$bits`, `$size`, `$countones`, `$onehot`, …) | evaluated or passed through as combinational logic |
| parameters, `localparam`, enum/typedef/struct types | resolved by the preamble passes before lowering, as in `veriflat` |
| ports of **interface** type (`bus_if.dev bus`) | kept as written — never inlined: the members are signals of the machine, read in guards, committed with `<=`, and usable as task actuals, each by its whole path (`bus.ack`) |

Everything outside this table is a **hard error with a cited rule**, never a
silent mis-lowering — see [What is rejected](#what-is-rejected).

---

## Reset

The statements **before the first wait** form the init segment: they execute
before the machine can be suspended, so their assignments are the reset
values. `verilower` turns them into the reset branch of the `always_ff`:

- the **reset signal** is named with `veriparse_reset`, which is required;
- the **active level** defaults to high, whatever the name of the signal;
  `veriparse_reset_level = 0` makes it active low;
- the **flavour** defaults to synchronous; `veriparse_reset_kind = "async"`
  adds the reset edge to the sensitivity list.

A register takes its reset value from an assignment in the init segment,
and the state register is always reset, to the entry state. A register the
init segment does not assign is lowered as a hand-written datapath register:
assigned in the states that write it, absent from the reset branch, and so
held through reset.

A reset value is **required** only for a register the process reads before
every path out of reset has assigned it. `f <= {d, f[7:0]};` reads `f`, so
without an init value it is an error:

```
register 'f' is read before every path out of reset assigns it, and the
init segment gives it no value
```

The behavioural source would read `x` there, and the lowered register
whatever the hardware powers up with. A register assigned whole before it is
read (`q <= d;`) needs no reset value, and neither does one assigned by
[selects](#select-targets) that cover it.

The reset cannot be *spelled* in the source (an `if (!rst_n)` inside the
process would be part of the program, not a reset), which is why it is
made from the init segment — ADR-0014 §5.2.

## Select targets

A `<=` may assign a part of a register: a bit select, a part select, an
indexed part select, an element of an unpacked array.

```systemverilog
@(posedge clk); f[15:8] <= d;      // a field captured a byte at a time,
@(posedge clk); f[7:0]  <= d;      // with no reset value
@(posedge clk); q <= f;            // every bit of f is assigned by now
```

- Two selects of one register in one segment must share no bit, and a
  whole `<=` cannot sit beside a select on the same path: a bit is
  committed once per path, like a register.
- A select assigns the bits it names. Reading the whole register needs all
  of them assigned, or a reset value; reading `f[15:8]` needs those bits.
- This bit tracking needs **constant bounds**: a literal, a parameter
  expression, an expression of an unrolled loop's index (`word[8*k +: 8]`).
  With a variable index (`bits[i] <= v`) or an array element
  (`mem[a] <= d`), the select must be the only `<=` to its register in its
  segment, and it assigns nothing for the reset rule: reading that register
  in the process then needs a reset value.
- The index is read like a right-hand side: a temporary, a task argument
  or a loop index may appear in it.
- Not accepted: a concatenation as a target (`{a, b} <= x`), and a select
  of a task's own argument: assign the argument whole, or have the task
  assign the select of the module-level signal itself.

## Chip enable

A chip enable is written **in the source**, on the waits:

```systemverilog
@(posedge clk iff en);
```

All waits must agree on the condition; the machine is then wrapped in a
single `if (en)` inside the clocked branch — the idiom synthesis tools map
to a clock-enable flip-flop (checked in CI: yosys maps the quick-start
example to `$sdffe` cells). Different conditions on different waits
(per-state enables) are rejected in v1.

---

## Loops

**Default: bounded loops unroll.** Every iteration contributes its own
states, uniformly, with no heuristic on the body — a `repeat (4)` around one
wait yields four states. The contract is hard: a bounded loop whose bound
does not fold to a constant (a kept parameter, an unresolvable expression)
is an **error** unless the loop is marked, never a silent rolled compile —
the same source must not produce differently-shaped machines depending on
what folded.

**`(* veriparse_no_unroll *)` keeps a loop rolled.** The loop becomes one
state group re-entered under an induced counter:

```systemverilog
q <= d;
(* veriparse_no_unroll *)
repeat (4) @(posedge clk);
done <= 1'b1;
```

lowers to a countdown register sized for the count, initialised on entry and
tested on the back-edge:

```systemverilog
  logic [1:0] __fsm_cnt;
  ...
        __fsm_state_0: begin
          q <= d;
          __fsm_cnt <= 2'd3;
          __fsm_state <= __fsm_state_1;
        end
        __fsm_state_1: if(__fsm_cnt != 2'd0) begin
          __fsm_cnt <= __fsm_cnt - 2'd1;
          __fsm_state <= __fsm_state_1;
        end
        else begin
          done <= 1'b1;
          __fsm_state <= __fsm_state_2;
        end
```

- A rolled `repeat (N)` accepts a **non-constant** `N`: the count is captured
  at loop entry, per IEEE 1800-2017 §12.7.2. It must then be a **plain
  signal**, whose declared width sizes the countdown; an expression
  (`repeat (n - 8'd2)`) is an error — bind it to a named signal first
  (`assign n2 = n - 8'd2;`).
- A rolled `for` drives the **author's own index register** (declared at
  module level) with its declared type, honouring the init, test, and step
  expressions — so the body can read the index, e.g. `data[i]`.
  It ends on the bound: 16 iterations need a 5-bit `i`, but logic outside
  the process that serves the loop can read `i[3:0]` and stay smaller.
- **Nesting**: each nesting depth owns one countdown (`__fsm_cnt`,
  `__fsm_cnt2`, …), sized for the largest count at that depth; sequential
  rolled loops at the same depth share it. Rolled and unrolled loops mix
  freely with `break`/`continue`.
- A `while` (or a hand-written counting shape that needs a custom re-arm
  point or exit) is a **data-dependent loop**: its condition is re-evaluated
  on the back-edge, no counter is induced. This is the escape hatch when the
  rolled `repeat`/`for` contract does not fit — see ADR-0014 §7.3.

**Waiting one edge, then until a condition.** A handshake wait must pass
at least one edge before it tests its condition. Written with the `while`
idiom, the leading wait is a state of its own:

```systemverilog
@(posedge clk); while (!beat) @(posedge clk);       // two states
```

The `do … while` loop tests after its body, and costs one state:

```systemverilog
do @(posedge clk); while (!beat);                   // one state
```

Or keep the `while` and lower with `--fsm-merge`, which folds the two
([Merging equivalent states](#merging-equivalent-states----fsm-merge)).

A loop with a cut point on **every** path through its body advances the
clock each lap. A lap that can complete with no wait (e.g. `break` skipping
the only wait, leaving a zero-delay path) is rejected as a zero-delay loop.

---

## Blocking temporaries

Inside a marked process, `=` and `<=` are **distinguished on purpose**
(ADR-0014 §6): `<=` writes a register; `=` names an intermediate value.

A blocking temporary is declared *in the process*, in a block containing no
wait, and lives until the block ends:

```systemverilog
begin
   logic [8:0] sum;
   sum   = a + b + carry_in;   // one wire: __fsm_t_sum = a + b + carry_in
   acc   <= sum[7:0];          // reads become the wire
   carry <= sum[8];
end
@(posedge clk);
```

Each assigned expression is **materialized as a `wire`** typed exactly by the
temporary's declaration (width, signedness), and every read is substituted
with it — so a 9-bit `sum` keeps its carry bit no matter what context it is
read in. Identical expressions assigned to same-typed temporaries share one
wire; constant right-hand sides are folded and truncated to the declared
width instead of materialized.

Rules the checker enforces:

- a temporary must be **assigned before read**, on every path;
- its scope must not contain a wait (its value cannot cross a clock edge —
  a value that must survive a cycle is a register: use `<=`);
- `=` to a **module-level** signal is not a temporary but a
  [decoded output](#decoded-outputs--module-level-), with its own rules.

A temporary may **shadow** a module-level name or an enclosing temporary:
it is renamed in the lowered text (`t` becomes `__fsm_t_t_0`).

---

## Decoded outputs — module-level `=`

A module-level signal assigned with `=` in the process is a **decoded
output**: it moves into one `always_comb` over the state register — the
classic Moore output decode — while every `<=` stays in the `always_ff`
with the transitions. The arm for a state carries the values assigned by
the paths *entering* it; the init segment's values become the comb's
reset branch and `default` arm.

```systemverilog
busy = 1'b1;              // decoded: one always_comb arm per state
q    <= q + 8'd1;         // registered: stays in the always_ff
@(posedge clk);
```

The rules, each a hard error when violated:

- **one discipline per signal** — a target cannot take both `=` and `<=`;
- **totality** — every path between two cut points assigns every decoded
  output (a rolled `repeat` lap cannot, so a decoded output crossing a
  rolled timer is spelled with the `while` idiom re-asserting per lap);
- **stability** — the value of a decoded output, and an *arrival guard*
  (a condition that selects between its values inside one state's arm,
  when paths arriving at that state assign different ones), may not read a
  register its own arriving path commits, nor a **raw input** (an input
  can change on the arrival edge itself; register it first, or see
  [Outputs that follow an input](#outputs-that-follow-an-input)), nor another
  decoded output not yet assigned. The rule is about what decides the
  output, not about the machine: a fork that only chooses the next state
  reads inputs freely, so `if (axi_tvalid) break;` beside a decoded
  `axi_tready` is the ordinary handshake wait;
- **coherency** — paths from different states arriving at one state must
  agree on the value.

A statement that reads a decoded output after its `=`, in the same
segment, reads it as the output holds it, at its declared width and sign:
with `logic [7:0] y`, `y = k + k; q <= {y, y};` lowers to
`q <= {unsigned'(8'(k + k)), unsigned'(8'(k + k))};`.

Self-advancing expression decode (`tx = data[i]` beside `i <= i + 1`)
cannot be a comb and stays a register — see ADR-0014 §6.2 for the
analysis. The state map lists each decoded output's per-state value.

## Outputs that follow an input

A decoded output says where the process is; it cannot read an input. An
output that follows an input within the cycle (a Mealy output) — a ready
passed through, a valid gated by the source — is written **beside the process**, in an
`assign` or an `always_comb` that reads the decoded outputs:

```systemverilog
(* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
initial begin
   n <= 2'd0;
   forever begin
      do begin sending = 1'b0; @(posedge clk); end while (!start);
      do begin
         sending = 1'b1;           // control: where the process is
         @(posedge clk);
         if (beat) n <= n + 2'd1;
      end while (!(beat && n == 2'd3));
   end
end

assign m_valid = sending && s_valid;
assign s_ready = sending && m_ready;
assign m_last  = sending && n == 2'd3;
assign beat    = m_valid && m_ready;
```

The process keeps the sequence and may read these signals in its
conditions (`beat`); the logic beside it is emitted as written.

## Tasks — reusable multi-cycle sub-sequences

A `task` called from the marked process is **inlined at each call
site** as a labelled block, so a repeated wait-pattern is written once
and called per use — states name as `<TASK>_<ordinal>` through the
usual label composition. The arguments are those of the list after the
task name or those declared in its body (`task t; input [7:0] d; …`),
and the statements need no `begin`/`end` around them. Arguments follow
measured IEEE §13.3 semantics:

- `input` is copy-in captured at the call — constants substitute,
  dynamic actuals cost one register. A constant is anything that folds
  at the call: a literal, a parameter expression, or an expression of
  the index of an unrolled loop (`take(i == 0)` in a `for` costs
  nothing). It stays a constant through the tasks the task calls, when
  it is passed on through an `input` formal the task only reads. The actual takes the formal's width and sign, as an
  assignment would: with a formal `logic [7:0] f`, `take(4'd3)` reads
  `8'd3`. A signal of another width or sign read before the task's first
  wait appears in the lowered text as `unsigned'(8'(x))`; the same cast
  appears wherever the tool forwards a value in the cycle it is
  assigned, such as the step of a rolled `for` index.
- `output`/`inout` written with `<=` get a private register with one
  copy-out committed at return — the actual holds through the task and
  takes the final value at the return edge, exactly as simulators
  behave. This needs a (default) **`static` task**: IEEE §6.21 bars
  `<=` to automatic storage, and the pass refuses it as vsim does.
- `output`/`inout` written with `=` are ordinary blocking temporaries,
  copied out at return — the no-wait helper shape, whose result lands
  the same cycle. `=` writes crossing a wait stay refused, and one
  formal cannot mix `=` and `<=`.
- `ref` and `const ref` (SystemVerilog, `task automatic` only per IEEE
  §13.5.2) substitute to the actual — a true alias, no copy, no
  register. Writes through a `ref` follow the decoded-output `=`
  discipline; `const ref` refuses writes. **A clock or enable can cross
  the task boundary only this way**: a copied-in formal never toggles
  again, so `@(posedge ck)` on one is refused with the `const ref`
  spelling in the message.

A task local that must survive the task's own waits hoists to one
module-level register shared by all call sites — `static` tasks only,
for the same §6.21 reason. Bounded loops in task bodies unroll when the
substituted bound is constant, roll under `(* veriparse_no_unroll *)`
(dynamic counts included), and the inlined-away task definition is
dropped when nothing else calls it. Recursion is refused.

Each call costs a copy of the task's states, which `--fsm-merge` does
not fold: the copies go on to different statements. To share one copy,
call the task once in a loop that does not unroll, and tell the calls
apart with a register:

```systemverilog
second <= 1'b0;
forever begin
    burst();                        // one copy of burst's states
    if (!second) a <= acc;
    else begin b <= acc; break; end
    second <= 1'b1;
end
```

Two uses of static storage are refused:

- a static task that holds a wait and has arguments or locals, called
  from several processes. Its calls share one storage (IEEE §13.3.1) and
  would overwrite each other's values: write `task automatic`, or one task
  per process;
- a `static` variable with an initial value (`static logic [7:0] n = 5;`),
  which keeps its value between two calls. Declare it in the module, give
  it its value before the first wait, and assign it with `<=`.

Two call conveniences follow IEEE §13.5.3 and §13.3:

- **Default argument values** — `task send(input logic [7:0] n = 8'd2);`
  called as `send();` takes the default, evaluated in the declaring
  scope (a package task's default resolves against package symbols).
  Trailing omission only; the blank placeholder `send(, x)` and named
  binding are not admitted yet.
- **Early `return`** — `if (abort) return;` jumps to the end of the task
  body, and an `output`/`inout` copy-out still runs, exactly as
  simulators behave. The return must be unconditional within its branch;
  a return inside a loop or case arm, or carrying a value, is refused.

```systemverilog
task phase(input logic v, input logic [7:0] hold);
    begin
        scl <= v;
        (* veriparse_no_unroll *)
        repeat (hold) @(posedge clk);
    end
endtask
// called per half-bit: phase(1'b0, T_LOW); phase(1'b1, T_HIGH); ...
```

### Package tasks

Tasks declared in a `package` work through both call forms — an import
(`import seqlib::*;`) or a scoped call (`seqlib::hold_n(clk, n);`) —
resolved by the package inliner before the machine is built. A package
body is a **closed scope** (IEEE §26.2): it cannot name module nets —
naming one is refused — so a package task reaches the machine only
through its formals. That pins the legal shapes: a package task that
*waits* takes its clock by `const ref` (making it automatic, so it owns
no `<=` storage); one that *commits* through `output`/`inout` `<=` is
static and cannot wait. Per-cycle pin-wiggling through registers stays
in module tasks, where direct visibility does it.

```systemverilog
package seqlib;
    task automatic hold_n(const ref logic ck, input logic [7:0] n);
        begin
            (* veriparse_no_unroll *)
            repeat (n) @(posedge ck);
        end
    endtask
endpackage
```

IEEE §13.5.2 wants a *variable* actual for `ref`/`const ref` — "nets
and selects into nets shall not be passed by reference" — and an ANSI
`input logic clk` port is a net. verilower enforces it: a clock or
enable port passed to a task by `const ref` must be declared with the
`var` kind, `input var logic clk`, which is also what conforming
simulators require of the behavioral source.

## Naming the states

State names are `localparam`s built from **block labels** — the language's
own naming construct, preserved by the tool:

```systemverilog
begin : IDLE
   r <= d;
end
begin : COUNT
   q <= q + 8'd1;
   @(posedge clk);
   q <= q + 8'd2;
   @(posedge clk);
end
begin : BIT
   begin : LOW  ... end
   begin : HIGH ... end
end
```

produces

```systemverilog
  localparam [2:0] __fsm_IDLE = 3'd0;
  localparam [2:0] __fsm_COUNT_0 = 3'd1;
  localparam [2:0] __fsm_COUNT_1 = 3'd2;
  localparam [2:0] __fsm_BIT_LOW = 3'd3;
  localparam [2:0] __fsm_BIT_HIGH = 3'd4;
```

- a label spanning several states gets ordinals (`_0`, `_1`, …);
- nested labels compose outward-in (`BIT` + `LOW` → `__fsm_BIT_LOW`);
- unlabeled states fall back to positional names (`__fsm_state_5`);
- the terminal hold state (emitted only when the process can end) is
  `__fsm_hold`.

The prefix is `__fsm` (then `__fsm2`, `__fsm3`, … for further marked
processes in the same module), or `veriparse_prefix` per process. A label
or hint colliding with an existing module-level name is an error, not a
silent rename.

## Encodings

`veriparse_encoding` selects the state encoding: `"binary"` (default),
`"one_hot"`, `"gray"`, or `"output"`. The first three change only the
`localparam` values and the state register width; the machine's shape is
identical.

When the encoding leaves values of the state register unused — a binary
or gray machine whose state count is not a power of two, a single-state
machine, any one-hot machine — the state `case` ends with a **`default`
arm that returns to the entry state**, as the `default: next_state = IDLE`
of a hand-written machine does. It assigns the state register only: the
other registers keep what they hold, so the machine restarts without its
init values, and only a reset restores those. The `always_comb` of the
decoded outputs shows the init values meanwhile, through its own `default`
arm. A `case` that names every value of the register carries no `default`.
The lowered file is clean under Verilator `-Wall` either way (no
`CASEINCOMPLETE`), and the arm was measured free of logic on the shipped
designs.

`"output"` carries the [decoded outputs](#decoded-outputs--module-level-)
in the state bits themselves: each output reads as a slice of the state
register (`always_comb begin busy = __fsm_state[0]; ... end`) — no decode
gates, no reset gating: the state register is already registered with a
reset, and the entry state's bits are the init values, so the outputs
reset through it like any registered output. States sharing an output
vector are separated by a disambiguation field. Values must be **literals** per state (constant expressions are
not folded — sizing is the simulator's job, IEEE §11.8.2). It requires every decoded output to
be **one constant per state** (a fork-arrival tree or a register-valued
expression is rejected), and the composed register may be wider than
binary — the trade is yours by hint.

A synthesis tool may recognize the machine and encode it again.
`--fsm-state-attribute` puts on the state registers the attribute that tells
it not to:

| Tool | Attribute |
|---|---|
| Vivado, Yosys | `--fsm-state-attribute 'fsm_encoding = "none"'` |
| Quartus | `--fsm-state-attribute 'syn_encoding = "user"'` (from its documentation, not tested) |

---

## Attribute reference

A marked process needs `veriparse_reset`, and `veriparse_reset_level = 0` when
its reset is active low. The other attributes are **hints** (ADR-0014 §3): each
one selects among correct alternatives, and has a default.

| Attribute | On | Effect | Default when absent |
|---|---|---|---|
| `veriparse_fsm` | the `initial` process | compiles this process (the opt-in) | process left untouched |
| `veriparse_reset = "<signal>"` | the process | names the reset signal: a port, a signal of the module or an interface member (`bus.rst_n`) | error (see [Reset](#reset)) |
| `veriparse_reset_level = 0\|1` | the process | reset active level | `1` |
| `veriparse_reset_kind = "sync"\|"async"` | the process | reset flavour of the generated `always_ff` | `"sync"` |
| `veriparse_encoding = "binary"\|"one_hot"\|"gray"\|"output"` | the process | state encoding; `"output"` puts the decoded outputs in the state bits ([Encodings](#encodings)) | `"binary"` |
| `veriparse_prefix = "<id>"` | the process | prefix for generated declarations; must be distinct across a module's marked processes | `__fsm`, `__fsm<N>` |
| `veriparse_no_unroll` | a `repeat`/`for` loop | keeps the loop rolled (induced countdown / index) | bounded loops unroll |

A hint that cannot take effect (a signal that does not exist, a
`veriparse_no_unroll` on something else than a loop, …) is an **error**, not a
warning — an inert attribute in the source would misdocument the design. An
unknown `veriparse_` attribute on the process is ignored with a warning.

---

## Merging equivalent states — `--fsm-merge`

By default the machine has one state per wait a run can reach, so a
waveform follows the source wait by wait. A wait no run reaches, after a
`forever` nothing breaks out of, gives no state.

`--fsm-merge` folds the states that do the same thing: the same decoded
outputs, and the same guards, commits and destinations — destinations
being the same once folded. The two waits of the handshake idiom are the
common case:

```systemverilog
@(posedge clk); while (!beat) @(posedge clk);   // one state under --fsm-merge
```

The registers and the decoded outputs behave the same on every cycle, so
the same testbench validates both forms. What changes is the machine:

- a merged state takes the name and the place of its first wait; the other
  states keep the names they have without the option, though not their
  encoded values;
- the state map lists, in `lines`, every source line the state stands for.

States are compared as written: two guards equal in effect and spelled
differently keep their states apart. The option applies to every marked
process of the run; `veriflat` takes it too, beside `--fsm`.

---

## Machine reports: state map, graphviz, waveforms

Alongside the lowered RTL, `verilower` documents what it built:

- **State map (JSON)** — always written to `<output>.fsm.json` (or
  `--state-map FILE`): per process, the state variable, width, encoding,
  entry state, the reset (signal, level, kind, reset registers),
  every state with its value and source line (`lines` when several waits
  share it, under `--fsm-merge`), and every transition with its guard and
  action. This is the machine in machine-readable form — for
  scripting, debug overlays, or documentation.

```json
{
  "processes": [
    {
      "module": "enable_line",
      "state_variable": "__fsm_state",
      "width": 3,
      "encoding": "binary",
      "entry": "__fsm_state_0",
      "reset": {"signal": "rst_n", "active_level": 0, "kind": "sync",
                "registers": ["done", "acc", "__fsm_state"]},
      "states": [
        {"name": "__fsm_state_0", "value": 0, "line": 8, "lines": [8]},
        ...
      ],
      "transitions": [
        {"from": "__fsm_state_0", "to": "__fsm_state_1",
         "guard": "", "action": "acc <= 8'd1"},
        ...
      ]
    }
  ]
}
```

- **Graphviz** — `--fsm-dot FILE` renders the machines as a state diagram
  (one cluster per process, entry state double-circled; `--fsm-dot-values`
  adds the register updates to the edges):

  ```sh
  verilower --sv -t enable_line -o out.sv --fsm-dot out.dot enable_line.sv
  dot -Tsvg out.dot -o out.svg
  ```

- **Waveform display** — `scripts/fsm_wavedisp.py` converts the state map
  into a [wavedisp](https://github.com/cclienti/wavedisp) description, so a
  waveform viewer shows symbolic state names instead of encoded values.

---

## What is rejected

The pass draws a hard line: inside the marked process, everything it accepts
lowers exactly, and everything else names its rule. The categories
(the full table, with one test per row, is ADR-0014 §9):

- **scheduling constructs with no hardware meaning**: delays (`#`), waits on
  data (`wait`), event triggers, multiple clocks or mixed edges, `fork`/`join`
  (write two marked processes rendezvousing through registers instead);
- **`always` marked** (rewrite as `initial forever` — the message says so);
- **impure calls**: functions with side effects,
  non-pure system calls (`$random`, `$display`, `$fopen`, …);
- **§6 violations**: a register committed twice on one path, a register
  read before assignment out of reset with no init value, a temporary read
  before assignment or crossing a wait, a bit of a register committed twice
  on one path through overlapping selects, a `<=` to a concatenation or to
  a select of a task formal, a signal taking both `=` and `<=`;
- **hierarchical names that leave the module**: `<=`, `=`, or a task actual
  through a path that is not a member of one of this module's interface
  ports (`u.q` into an instance) — it names storage no machine here owns;
- **hierarchical names into the procedural code**: a path into a task or a
  function, its arguments or its blocks (`put.data`, `f.t`, `b.m` inside a
  task), or into a block of a process by more than its label (`p.blk.t`).
  Vivado reads none of them; a block of a process is read by its one label
  (`p.t`), and a local by its own name. This rule is not verilower's own:
  `veriflat` refuses the same paths (ADR-0030 §2);
- **hierarchical names indexed by a variable** (`bus[i].d`): no static
  identity, so the machine cannot tell two of them apart — index with a
  constant, or select outside the process;
- **structural hazards**: zero-delay loops, a bounded loop whose bound
  stopped folding without `(* veriparse_no_unroll *)`, a register also
  driven by another process / `assign` / instance output (multi-driver,
  checked across generate blocks and task calls), case items with x/z in a
  forking `case`;
- **inert hints** (see [Attribute reference](#attribute-reference)).

Infeasible paths are pruned before checking: a path guarded by `send` and
`!send` at once is not walked, so it can neither create a state nor trigger
a false diagnostic.

The deferral list — what is rejected today and what would lift it
(`casez` guards, `fork`/`join` decomposition, …) — is
ADR-0014 §15.

---

## Validation

Every feature is backed by a differential cosimulation: the behavioural
source and the lowered machine run under **the same testbench**, and their
outputs are compared cycle by cycle (the reference leads by the reset
latency; the harness aligns them). The shipped suite covers straight lines,
enables, branches, rolled and nested counters, mixed loop nests, jumps,
temporaries, and complete designs (RS232 TX/RX, an RMII MAC receiver
benched three ways: behavioural vs lowered vs the original hand-written
FSM).

Simulating the *behavioural input* requires timing-control support:
**Verilator ≥ 5.050 with `--timing`** — earlier Verilators execute
initial-block `<=` immediately (no NBA delay) and corrupt the reference.
The *lowered output* is plain synchronous RTL and runs anywhere, including
2-state and synthesis flows.

**Bench convention.** A bench that compares the behavioural source with
its lowering drives its stimuli with `<=` and samples on `posedge`, reading
the values committed at the previous edge. This matters for a decoded
output: in the behavioural source it changes at the clock edge itself, in
the active region, so a bench process that reads it right after its own
`@(posedge clk)` sees the old or the new value depending on the simulator.
The lowered RTL has no such race. An existing RTL bench that samples
another way needs the output registered (`<=`) to take the behavioural
source as a drop-in; that costs one flip-flop. The reset is asserted at
time zero only: the behavioural source cannot honour a later pulse.
