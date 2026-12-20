TODO
====

Items are grouped by kind of work; each starts with the date it was recorded and tags for what it
touches:

- ``[parser]``, ``[preprocessor]``: syntax;
- ``[evaluator]``: constant evaluation and folding (``ExpressionEvaluation``,
  ``FunctionEvaluation``, ``ConstantFolding``);
- ``[types]``: typedef, struct, enum, parameter types;
- ``[flatten]``: instances, binding, hierarchical names, loop unrolling;
- ``[verilower]``: FSM lowering;
- ``[generator]``: printed output;
- ``[obfuscator]``, ``[diagnostics]`` (checks, error codes, logging), ``[ast]``, ``[perf]``,
  ``[docs]``, ``[test]``;
- ``[tools]``: depends on how Verilator, Yosys or Vivado behave.

Newest first in each section.

Fix
---

Legal input gives a wrong result (a wrong value, a valid design rejected, a fault in the printed output).

#. 2026-12-20: [verilower] A loop index declared in the module and read after an unrolled loop is
   never assigned in the lowered module: ``for (i = 0; i < 4; i++) ... break;`` then
   ``seen <= 3'(i);`` prints ``seen <= 3'(i)`` in every exit state, ``i`` undriven. Each exit state
   knows the index: it should read its constant there. The rolled loop keeps ``i`` a register and
   is right.

#. 2026-12-17: [verilower] A static task of an interface or of a package called from processes of
   several modules shares one storage in the source (IEEE 1800-2017 §13.3.1) and not in the lowered
   modules. The check of ADR-0014 §7.4 sees one module at a time.

#. 2026-12-12: [evaluator] A conditional operator with a constant selector and a concatenation as an
   operand (``(N > 4) ? {a, 1'b0} : 5``) is not folded: a parameter or a generate condition that
   holds one is left as written (ADR-0028 §5).

#. 2026-12-06: [flatten] A declaration of an instance that nothing in its own module reads,
   referenced from the parent only (``u.v``), is removed with the instance's unused logic before the
   parent's reference is resolved, then rejected by ``OutputCheck``. Outside references must count as
   uses (ADR-0025 §6).

#. 2025-01-01: [types][obfuscator] AnnotateDeclaration and ModuleObfuscator do not rename typedef names (e.g.
   my_struct_t) because they are stored as plain string attributes in the AST, not as Identifier subtrees.
   If obfuscation or systematic renaming of type names is ever required, a dedicated typedef-name rename path
   must be added to both passes.

#. 2018-12-12: [generator] Verilog generator: assign and ternary operator are not properly indented (see flattener alu_dsp test).

Gap
---

Legal input is refused with a clear error, or left unfolded.

#. 2026-12-20: [verilower] Mealy outputs (ADR-0014 §15): a decoded output that reads an input or
   carries a register-valued expression, such as the index of a loop or a slice chosen per state
   (``m_axi_tdata = to_lanes(reply_vec[335 - 64*j -: 64])`` in the reply loop). Today the
   process decodes an index and a datapath outside it reads it, as in the verilog-ip ARP
   responders. Needs its own ADR: the output then moves inside the cycle.

#. 2026-12-20: [verilower] A register read before every path out of reset assigns it, with no
   init value, is an error (ADR-0014 §6). Without an init value it is not in the reset branch, so
   the source and the lowered module both read it unreset, and agree. Accept it, with a warning,
   when the author leaves the init out; the verilog-ip ARP sources give ``sha_q``, ``spa_q`` and
   ``my_ip_q`` a reset the hand-written designs do not have only to pass the check, on reads a
   frame check or an unused function argument makes dead. Amends ADR-0014 §6: to decide.

#. 2026-12-19: [parser][types] Accept any data type in a parameter declaration. IEEE 1800-2017 A.2.1.1
   gives ``parameter data_type_or_implicit list_of_param_assignments``, and the same for
   ``localparam``; the grammar has a fixed list of keywords instead (``integer``, ``real``,
   ``logic``, ``int``, ``bit``, ``byte``, ``shortint``, ``longint``, or an implicit range). In a
   module item and in a header parameter list alike, these are syntax errors:

   - a named type: a typedef (``localparam b_t C = 3;``), a package type (``pk::b_t``), an enum or
     a struct typedef, a type parameter (``#(parameter type T = int, parameter T C = 3)``);
   - an inline ``struct packed { … }`` or ``enum { … }``;
   - the keywords ``shortreal``, ``realtime``, ``time`` and ``reg``;
   - a signing after the type: ``logic signed [3:0]``, ``bit signed [3:0]``, ``int unsigned``;
   - unpacked dimensions: ``localparam int C [2] = '{1, 2};``.

   Grammar: use the ``data_type`` rule. A named type cannot fold into it directly: a type name
   followed by a second name meets the module-instance form (``m i (…)``), so it needs a dedicated
   rule, as the other declarations have.

   Passes: ``ParameterInliner``, ``LocalparamInliner`` and ``ParamValue::convert`` run before
   ``TypedefInliner`` and know only keyword types. Each new form needs a test through the whole
   pipeline, among them ``typedef real r_t; parameter r_t P = 3; localparam int Q = P / 2 * 2;``,
   where Q must be 3 (ADR-0029 §4). Write an ADR first.

#. 2026-12-17: [verilower] Support a ``static`` variable with an initial value in a marked process
   or in a task it calls, now refused (ADR-0014 §7.4): declare it in the module with that value,
   and lower ``n = n + a; q <= n;`` to ``n <= n + a; q <= n + a;``, also under branches. Keeping
   the call of the task instead does not work: Vivado 2026.2 builds no register for the variable.

#. 2026-12-12: [evaluator][tools] ``FunctionEvaluation`` does not know whether a call is written in a
   constant expression (ADR-0028 §5): a static function that calls itself, or that has an
   initialized variable, is never evaluated, where Icarus Verilog and Verilator evaluate it for a
   parameter value.

#. 2026-12-12: [parser] An ``output`` or ``inout`` argument on a function (IEEE 1800-2017 §13.4)
   is a syntax error, in the argument list and in the body.

#. 2026-12-06: [flatten] Names in unrolled loops (ADR-0025 §6). Three cases are refused today with a
   clear error: a named block inside an unrolled loop (``for … begin : gl always_comb begin : pb``,
   copied under the same name by each iteration, ``block 'pb' is declared twice``) and a reference
   into it (``gl[0].pb.q``); a path through an instance into a block of its generate loop
   (``u.gl[1].v``); a reference to a sibling block of an unrolled generate loop (``scope3.v``).
   ``LoopUnrolling`` must rename the blocks of an iteration with its declarations and record the
   names it gives, as ``ModuleFlattener`` does for an instance.

#. 2026-12-06: [parser] ``.*`` implicit port connections (IEEE 1800-2017 §23.3.2.4) are a syntax
   error.

#. 2026-12-06: [parser][tools] A select written on a concatenation (``{a, b}[i]``, IEEE 1800-2017 A.8.4)
   is a syntax error. Icarus Verilog and Yosys refuse it too; Verilator accepts it.

#. 2026-12-06: [flatten][types] ``disable`` of a block renamed by the flattener, and enum items declared
   with a range (``A[3]``, IEEE 1800-2017 §6.19.2), are not handled (recorded with PR #65). Optional.

#. 2026-08-17: [flatten][verilower] Hierarchical subroutine calls — the interface-port form
   landed (ADR-0015): the grammar parses the general hierarchical ``tf_call``
   (measured conflict-free) and ``HierCallResolution`` splices ``bus.ping()``
   through a non-virtual interface port into the caller for verilower and
   veriflat alike. Still parked, with the analysis in ADR-0015 §8: ``u.t()``
   into a module instance, subroutines of a *locally instantiated* interface
   (splice/prefix name collision, §3.2), bodies reaching interface
   parameters/types/sibling subroutines (closure), and modport
   ``import``/``export`` prototypes.

#. 2026-05-27: [preprocessor] Support ``\`begin_keywords``/``\`end_keywords`` (§22.14).
   Requires refactoring the main scanner (lib/src/parser/verilog/verilog_scanner.ll:101–175)
   to use a keyword-version stack instead of the single m_sv_mode flag. Essentially
   unused in synthesizable RTL; we punted in the design.

#. 2018-12-04: [flatten] How to manage inout during module flatten binding.

Feature
-------

A new capability or optimisation the standard does not require.

#. 2026-12-20: [verilower][generator] Smaller lowered code: fold the constant guards left by
   unrolling (``if (1'b0)``, ``if (1'b1)``: 60 in the verilog-ip ARP lowered at 64 bits), and
   print the actions of a state once rather than in each branch of its transition (the SPA
   capture of the 64-bit ARP appears 20 times). Synthesis gives the same netlist; the printed
   file and its reading shrink.

#. 2026-12-20: [verilower][generator] Keep the chosen encoding through synthesis: print
   ``(* fsm_encoding = "none" *)`` on the state register. Vivado infers an FSM from the lowered
   state register and re-encodes it (one-hot or sequential), which undoes ``veriparse_encoding``:
   on verilog-ip, uart_reg_if lowered goes from 116 LUT / 312 FF to 104 / 307 with the attribute,
   and the 64-bit ARP with ``"output"`` from 132 LUT to 119, the hand-written figures. Other tools
   ignore the attribute. An option should leave it out for those who want the tool's re-encoding,
   which buys slack (+1.61 ns against +1.21 on uart_reg_if).

#. 2026-12-20: [verilower] One parameterized module for several lowerings: a parameter that
   changes the states (the stream width of the verilog-ip ARP) gives one module per value today
   (``_w8`` .. ``_w64``). An option such as ``--variants DATA_WIDTH=8,16,32,64`` could print a
   module keeping the parameter and choosing the lowering by ``generate``, a drop-in for the
   parameterized hand-written design. To discuss before any work: naming, ports that depend on
   the parameter, the state map.

#. 2026-12-17: [verilower] Share the states of a long task that a process calls many times: one
   group of states and a register that holds the state to return to, as an optional transformation
   of the machine (ADR-0014 §7.4 inlines every call).

#. 2026-12-14: [verilower][tools] A select of a value forwarded in the cycle it is assigned is printed as
   a select of a concatenation (``d[{unsigned'(5'(i + 1))}[2:0]]``, for ``d[i[2:0]]`` on the index
   of a rolled ``for``, as a read or as the index of a select target, ADR-0014 §6.4). The form is
   legal (IEEE 1800-2017 A.8.4) and Verilator 5.054 and Vivado 2026.2 accept it; Yosys 0.67
   refuses it. A wire, as ADR-0014 §6.1 gives a temporary, would suit Yosys. Optional: Vivado is
   the synthesis tool the lowered files are measured with.

#. 2025-01-01: [types] DeadcodeElimination could be extended to remove truly unused Typedef nodes.
   Currently Typedef is not in the VariableBase category so it is never removed, which is safe but conservative.
   Dead typedefs are harmless so this is low priority.

#. 2019-02-19: [obfuscator] Obfuscate module instance name

#. 2019-02-05: [generator] Improved rendering of unnamed ports/parameter instance in verilog generator (put everything on a line).

#. 2018-10-02: [diagnostics] Check consistency of localparam/parameter rvalue width regarding width declared (ex: parameter [1:0] P = 3'd2)

#. 2018-10-02: [diagnostics] Add an analysis method (or dedicated pass ?) that checks consistency of all assignation widths regarding
   declaration.

#. 2018-08-28: [diagnostics] Manage error codes: OK, PASS_FAILED, SYNTAX_ERROR, ...

Refactor
--------

Internal change with no change in behaviour (also docs and tests).

#. 2026-12-12: [parser][ast] One form for subroutine arguments. ``task t(input [7:0] d);`` gives
   ``Arg`` nodes in the argument list, ``task t; input [7:0] d; …`` gives ``Port`` statements in
   the body, with an optional second declaration of the same name (IEEE 1800-2017 §13.3, §13.4;
   IEEE 1364-2005 §10.2.1, §10.4.1). The parser should build the same argument list for both and
   record that it was written in the body, so the generator prints it back as written. This removes
   ``SubroutinePortNormalizer`` and the second reading in ``FunctionEvaluation``, and gives one form
   to the other passes that read the list (``NameResolution``, ``StructLowering``,
   ``TypedefInliner``, ``VariableFolding``, ``BranchSelection``, ``ExpressionEvaluation``,
   ``HierCallResolution``, ``OutputCheck``), which were not checked against the body form. To
   settle: an argument whose type reads a parameter declared in the body (ADR-0014 §7.4).

#. 2026-12-06: [evaluator] ``ConstantFolding`` gives an assignment's source the width of its destination only
   when the destination is a whole variable: a source assigned to a select or a part-select
   (``v[3:0] = …``) is not given the destination's width (ADR-0027 §5). The other half of this
   item, a name declared with different types in different scopes, is settled: names are unique
   in a module since ``ScopeResolution`` (ADR-0030).

#. 2026-12-06: [docs] ``CLAUDE.md`` and ADRs 0001, 0003, 0005, 0006 and 0015 name
   ``docs/verilog-std-1364-2005.pdf``; cite the standard by name only, as ADR-0026 does.

#. 2019-01-31: [ast] Add a static method in all AST classes that returns the nodetype. This could be useful to get the
   node type of a AST class in a templated code (avoid code duplication in ModuleObfuscator::rename_procs, C++14 does
   not allow enumclass as a template parameter).

#. 2019-01-29: [ast] Move the seed init from Veriparse::Passes::Analysis::UniqueDeclaration::seed into a separate
   class/header.

#. 2019-01-27: [diagnostics] Yaml importer, change std::cerr to LOG_ERROR

#. 2018-12-06: [test][flatten] Add a test in module instance normalization to trig instance name collision during array splitting.

#. 2018-12-03: [ast] Check if Senslist can be removed and replaced directly by Sens::List.

#. 2018-08-18: [perf] Use references on shared pointer in method and function to improve the speedup.

Check
-----

Something to investigate or confirm before deciding.

#. 2026-12-14: [verilower][tools] Check again whether Verilator follows IEEE 1800-2017 §10.4.2 for two
   ``<=`` to one register in one time step when the one that executes last is written first:
   ``forever begin b <= 1; @(posedge clk); b <= 0; end`` leaves ``b`` at 0 on Verilator 5.054,
   where the standard and Icarus Verilog 13.0 give 1. Two ``<=`` in source order (``a <= 0;
   a <= 1;``, ``q[i] <= c; q[0] <= d;``) agree on both. Once Verilator agrees, the rule of one
   commit per register and path (ADR-0014 §6, §6.4) can be relaxed to last-wins; until then it
   could only be relaxed for commits in source order.
