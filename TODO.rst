Mechanics
---------

#. 2019-01-31: Add a static method in all AST classes that returns the nodetype. This could be useful to get the
   node type of a AST class in a templated code (avoid code duplication in ModuleObfuscator::rename_procs, C++14 does
   not allow enumclass as a template parameter).

#. 2019-01-29: Move the seed init from Veriparse::Passes::Analysis::UniqueDeclaration::seed into a separate
   class/header.

#. 2019-01-27: Yaml importer, change std::cerr to LOG_ERROR

#. 2018-12-03: Check if Senslist can be removed and replaced directly by Sens::List.

#. 2018-08-18: Use references on shared pointer in method and function to improve the speedup.

#. 2018-08-28: Manage error codes: OK, PASS_FAILED, SYNTAX_ERROR, ...


Functional
----------

#. 2026-08-17: [passes] Hierarchical subroutine calls — the interface-port form
   landed (ADR-0015): the grammar parses the general hierarchical ``tf_call``
   (measured conflict-free) and ``HierCallResolution`` splices ``bus.ping()``
   through a non-virtual interface port into the caller for verilower and
   veriflat alike. Still parked, with the analysis in ADR-0015 §8: ``u.t()``
   into a module instance, subroutines of a *locally instantiated* interface
   (splice/prefix name collision, §3.2), bodies reaching interface
   parameters/types/sibling subroutines (closure), and modport
   ``import``/``export`` prototypes.

#. 2019-02-19: Obfucate module instance name

#. 2019-02-05: Improved rendering of unnamed ports/parameter instance in verilog generator (put everything on a line).

#. 2018-12-12: Verilog generator: assign and ternary operator are not properly indented (see flattener alu_dsp test).

#. 2018-12-06: Add a test in module instance normalization to trig instance name collision during array splitting.

#. 2018-12-04: How to manage inout during module flatten binding.

#. 2026-05-27: [preprocessor] Support ``\`begin_keywords``/``\`end_keywords`` (§22.14).
   Requires refactoring the main scanner (lib/src/parser/verilog/verilog_scanner.ll:101–175)
   to use a keyword-version stack instead of the single m_sv_mode flag. Essentially
   unused in synthesizable RTL; we punted in the design.

#. 2018-04-17: Manage properly recursion in function and task as done in anotate_declaration.

#. 2018-10-02: Check consistency of localparam/parameter rvalue width regarding width declared (ex: parameter [1:0] P = 3'd2)

#. 2018-10-02: Add an analysis method (or dedicated pass ?) that checks consistency of all assignation widths regarding
   declaration.

#. 2025-01-01: [SV typedef/struct] DeadcodeElimination could be extended to remove truly unused Typedef nodes.
   Currently Typedef is not in the VariableBase category so it is never removed, which is safe but conservative.
   Dead typedefs are harmless so this is low priority.

#. 2025-01-01: [SV typedef/struct] AnnotateDeclaration and ModuleObfuscator do not rename typedef names (e.g.
   my_struct_t) because they are stored as plain string attributes in the AST, not as Identifier subtrees.
   If obfuscation or systematic renaming of type names is ever required, a dedicated typedef-name rename path
   must be added to both passes.

#. 2026-12-06: [passes] ``ConstantFolding`` uses the width of an assignment's destination only for
   a whole variable, and ``VariableFolding`` and ``LoopUnrolling`` know the type of a variable only
   when every declaration of its name gives the same one: there is no symbol table with scopes
   (ADR-0027 §5).

#. 2026-12-06: [passes] Names in unrolled loops (ADR-0025 §6). Three cases are refused today with a
   clear error: a named block inside an unrolled loop (``for … begin : gl always_comb begin : pb``,
   copied under the same name by each iteration, ``block 'pb' is declared twice``) and a reference
   into it (``gl[0].pb.q``); a path through an instance into a block of its generate loop
   (``u.gl[1].v``); a reference to a sibling block of an unrolled generate loop (``scope3.v``).
   ``LoopUnrolling`` must rename the blocks of an iteration with its declarations and record the
   names it gives, as ``ModuleFlattener`` does for an instance.

#. 2026-12-06: [passes] A declaration of an instance that nothing in its own module reads,
   referenced from the parent only (``u.v``), is removed with the instance's unused logic before the
   parent's reference is resolved, then rejected by ``OutputCheck``. Outside references must count as
   uses (ADR-0025 §6).

#. 2026-12-06: [parser] ``.*`` implicit port connections (IEEE 1800-2017 §23.3.2.4) are a syntax
   error.

#. 2026-12-06: [parser] ``parameter logic signed [3:0] P = …`` is a syntax error: the signing after
   an explicit data type is not accepted in a parameter declaration (IEEE 1800-2017 A.2.2.1).

#. 2026-12-06: [parser] A select written on a concatenation (``{a, b}[i]``, IEEE 1800-2017 A.8.4)
   is a syntax error. Icarus Verilog and Yosys refuse it too; Verilator accepts it.

#. 2026-12-06: [passes] ``disable`` of a block renamed by the flattener, and enum items declared
   with a range (``A[3]``, IEEE 1800-2017 §6.19.2), are not handled (recorded with PR #65). Optional.

#. 2026-12-06: [docs] ``CLAUDE.md`` and ADRs 0001, 0003, 0005, 0006 and 0015 name
   ``docs/verilog-std-1364-2005.pdf``; cite the standard by name only, as ADR-0026 does.

#. 2026-12-12: [parser] One form for subroutine arguments. ``task t(input [7:0] d);`` gives
   ``Arg`` nodes in the argument list, ``task t; input [7:0] d; …`` gives ``Port`` statements in
   the body, with an optional second declaration of the same name (IEEE 1800-2017 §13.3, §13.4;
   IEEE 1364-2005 §10.2.1, §10.4.1). The parser should build the same argument list for both and
   record that it was written in the body, so the generator prints it back as written. This removes
   ``SubroutinePortNormalizer`` and the second reading in ``FunctionEvaluation``, and gives one form
   to the other passes that read the list (``NameResolution``, ``StructLowering``,
   ``TypedefInliner``, ``VariableFolding``, ``BranchSelection``, ``ExpressionEvaluation``,
   ``HierCallResolution``, ``OutputCheck``), which were not checked against the body form. To
   settle: an argument whose type reads a parameter declared in the body (ADR-0014 §7.4).

#. 2026-12-12: [passes] ``FunctionEvaluation`` does not know whether a call is written in a
   constant expression (ADR-0028 §5): a static function that calls itself, or that has an
   initialized variable, is never evaluated, where Icarus Verilog and Verilator evaluate it for a
   parameter value.

#. 2026-12-12: [parser] An ``output`` or ``inout`` argument on a function (IEEE 1800-2017 §13.4)
   is a syntax error, in the argument list and in the body.

#. 2026-12-12: [passes] A call to a function whose return type is a ``typedef`` is folded to a
   value without the width of the type: ``{tf(3), 1'b0}`` with ``tf`` returning ``logic [7:0]``
   becomes ``{3, 1'b0}`` (ADR-0028 §5).

#. 2026-12-12: [passes] A conditional operator with a constant selector and a concatenation as an
   operand (``(N > 4) ? {a, 1'b0} : 5``) is not folded: a parameter or a generate condition that
   holds one is left as written (ADR-0028 §5).

#. 2026-12-16: [verilower] A ``real`` local of a marked process (``real t; t = a;``) is lowered to
   a one-bit ``wire``, with no message, and the actual of a ``real`` formal that is not constant is
   read at its own type (``f / 2`` divides integers). A ``real`` written at run time is not
   synthesizable: a clear error would do (ADR-0014 §6.1, §7.4).

#. 2026-12-16: [passes] ``LoopUnrolling`` and ``BranchSelection`` put the statements of an
   iteration or of a constant branch in the block around them, and the scope of their variables is
   lost. After ``if (1) begin logic [7:0] t; t = v; end``, a read of an outer ``t`` takes the inner
   one, with no message in a block of a marked process. Directly in the body of a task, and
   outside the marked processes, two such blocks, or two ``for (int i ...)``
   loops, that declare ``t`` are refused, or leave a declaration after a statement
   in the output, which is not legal (IEEE 1800-2017 A.6.3).

#. 2026-12-13: [passes] ``ExpressionEvaluation`` folds a comparison with a real operand to a real
   ``1.0`` instead of a one-bit value (IEEE 1800-2017 §11.4.4): an integer literal passed to a
   ``real`` task formal compared in the body lowers to a real inside a concatenation.

#. 2026-12-14: [verilower] A select of a value forwarded in the cycle it is assigned is printed as
   a select of a concatenation (``d[{unsigned'(5'(i + 1))}[2:0]]``, for ``d[i[2:0]]`` on the index
   of a rolled ``for``, as a read or as the index of a select target, ADR-0014 §6.4). The form is
   legal (IEEE 1800-2017 A.8.4) and Verilator 5.054 and Vivado 2026.2 accept it; Yosys 0.67
   refuses it. A wire, as ADR-0014 §6.1 gives a temporary, would suit Yosys. Optional: Vivado is
   the synthesis tool the lowered files are measured with.

#. 2026-12-14: [verilower] Check again whether Verilator follows IEEE 1800-2017 §10.4.2 for two
   ``<=`` to one register in one time step when the one that executes last is written first:
   ``forever begin b <= 1; @(posedge clk); b <= 0; end`` leaves ``b`` at 0 on Verilator 5.054,
   where the standard and Icarus Verilog 13.0 give 1. Two ``<=`` in source order (``a <= 0;
   a <= 1;``, ``q[i] <= c; q[0] <= d;``) agree on both. Once Verilator agrees, the rule of one
   commit per register and path (ADR-0014 §6, §6.4) can be relaxed to last-wins; until then it
   could only be relaxed for commits in source order.
