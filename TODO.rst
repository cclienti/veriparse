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

#. 2020-05-01: In variable folding, the state map should store not only the node value but also the
   dimension of the variable to properly slice results.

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

#. 2026-12-06: [passes] Constant folding does not follow the width and sign rules of the standard
   (IEEE 1800-2017 §11.6, §11.8.1, §11.8.2). The folder grows the result so the value stays exact
   (``+`` gives one more bit, ``*`` the sum of the widths) and marks it signed when any operand is
   signed. ``3'd7 + 3'd1`` folds to ``4'd8``: right for a wide destination, wrong wherever the lost
   carry is read (``{3'd7 + 3'd1, a}`` is one bit too wide, ``(3'd7 + 3'd1) == 3'd0`` gives ``1'b0``,
   ``(3'd7 + 3'd1) >> 1`` gives 4 for 0, ``S >>> 1`` is narrower than ``S``). A cast around the grown
   result cannot fix it: the error is made inside the expression. Decided approach: propagate the
   width. Fold at the expression's own width in a self-determined position (operand of a
   concatenation or replication, ``$bits``, index, shift amount), at the larger of the two widths
   when the destination is known (typed parameter, assignment), and when the context is unknown
   (constant beside a signal) fold only if no operator loses a bit and no value is negative, else
   leave the expression as written. Result is unsigned when any operand is unsigned. Own PR with an
   ADR; 35 operators in ``expression_operators_intconst.cpp``, many reference files to review.
   Listed in ADR-0026 §6.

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

#. 2026-12-06: [passes] An untyped parameter whose value is an expression is inlined as written,
   without sizing (ADR-0026 §6). Rare; optional.

#. 2026-12-06: [passes] ``disable`` of a block renamed by the flattener, and enum items declared
   with a range (``A[3]``, IEEE 1800-2017 §6.19.2), are not handled (recorded with PR #65). Optional.

#. 2026-12-06: [docs] ``CLAUDE.md`` and ADRs 0001, 0003, 0005, 0006 and 0015 name
   ``docs/verilog-std-1364-2005.pdf``; cite the standard by name only, as ADR-0026 does.
