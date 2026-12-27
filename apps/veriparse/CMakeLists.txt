cmake_minimum_required (VERSION 3.15...3.27)
project (veriparse_apps)
set(CMAKE_EXPORT_COMPILE_COMMANDS on)
enable_testing()


#----------------------------------------
# Visit subdirs
#----------------------------------------

add_subdirectory(veriflat)
add_subdirectory(verilower)
add_subdirectory(veriobf)
add_subdirectory(veridump)
add_subdirectory(veripp)

#----------------------------------------
# Installation
#----------------------------------------

install(DIRECTORY test/dclkfifolut
        DESTINATION share/veriparse/examples)
install(DIRECTORY test/tiny_aes_128
        DESTINATION share/veriparse/examples)
install(DIRECTORY test/double_fpu-master
        DESTINATION share/veriparse/examples)
#----------------------------------------
# Cosim tests (label "cosim") — verilator-built C++ model of the design
# (optionally via veriflat), GoogleTest harness drives it. Each test
# opt-ins by shipping a test/<name>/cosim/test_<top>.cpp harness.
#----------------------------------------

if(NOT WIN32)
  find_package(verilator CONFIG QUIET)
  set(_verilator_version "")
  if(verilator_FOUND)
    # The floor is semantic (ADR-0014 §11): earlier versions execute an
    # initial block's nonblocking assignments as blocking, corrupting a
    # behavioural reference into a baffling divergence at run time.
    execute_process(COMMAND ${VERILATOR_BIN} --version
                    OUTPUT_VARIABLE _verilator_version_line
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    string(REGEX MATCH "[0-9]+\\.[0-9]+" _verilator_version "${_verilator_version_line}")
  endif()
  if(NOT verilator_FOUND)
    message(STATUS "Veriparse Apps: verilator not found, skipping cosim tests")
  elseif(_verilator_version VERSION_LESS 5.050)
    message(STATUS "Veriparse Apps: verilator ${_verilator_version} < 5.050 "
                   "(initial-block nonblocking assignments run as blocking), "
                   "skipping cosim tests")
  else()
    include(${CMAKE_SOURCE_DIR}/cmake/modules/add_cosim_test.cmake)
    include(${CMAKE_SOURCE_DIR}/cmake/modules/add_sv_cosim_test.cmake)
    include(${CMAKE_SOURCE_DIR}/cmake/modules/add_verilower_sv_cosim.cmake)

    foreach(_aes_width 128 192 256)
      set(_aes_sources
        ${CMAKE_CURRENT_SOURCE_DIR}/test/tiny_aes_${_aes_width}/src/aes_${_aes_width}.v
        ${CMAKE_CURRENT_SOURCE_DIR}/test/tiny_aes_${_aes_width}/src/round.v
        ${CMAKE_CURRENT_SOURCE_DIR}/test/tiny_aes_${_aes_width}/src/table.v)
      set(_aes_harness
        ${CMAKE_CURRENT_SOURCE_DIR}/test/tiny_aes_${_aes_width}/cosim/test_aes_${_aes_width}.cpp)

      add_cosim_test(
        NAME test_cosim_tiny_aes_${_aes_width}_dut
        TOP_MODULE aes_${_aes_width}
        NO_VERIFLAT
        VERILOG_SOURCES ${_aes_sources}
        HARNESS ${_aes_harness}
      )
      add_cosim_test(
        NAME test_cosim_tiny_aes_${_aes_width}_flat
        TOP_MODULE aes_${_aes_width}
        VERILOG_SOURCES ${_aes_sources}
        HARNESS ${_aes_harness}
      )
    endforeach()

    set(_fpu_sources
      ${CMAKE_CURRENT_SOURCE_DIR}/test/double_fpu-master/src/fpu_double.v
      ${CMAKE_CURRENT_SOURCE_DIR}/test/double_fpu-master/src/fpu_add.v
      ${CMAKE_CURRENT_SOURCE_DIR}/test/double_fpu-master/src/fpu_div.v
      ${CMAKE_CURRENT_SOURCE_DIR}/test/double_fpu-master/src/fpu_exceptions.v
      ${CMAKE_CURRENT_SOURCE_DIR}/test/double_fpu-master/src/fpu_mul.v
      ${CMAKE_CURRENT_SOURCE_DIR}/test/double_fpu-master/src/fpu_round.v
      ${CMAKE_CURRENT_SOURCE_DIR}/test/double_fpu-master/src/fpu_sub.v)
    set(_fpu_harness
      ${CMAKE_CURRENT_SOURCE_DIR}/test/double_fpu-master/cosim/test_fpu.cpp)

    add_cosim_test(
      NAME test_cosim_double_fpu_dut
      TOP_MODULE fpu
      NO_VERIFLAT
      VERILOG_SOURCES ${_fpu_sources}
      HARNESS ${_fpu_harness}
    )
    add_cosim_test(
      NAME test_cosim_double_fpu_flat
      TOP_MODULE fpu
      VERILOG_SOURCES ${_fpu_sources}
      HARNESS ${_fpu_harness}
    )

    set(_dclkfifo_sources
      ${CMAKE_CURRENT_SOURCE_DIR}/test/dclkfifolut/src/dclkfifolut.v
      ${CMAKE_CURRENT_SOURCE_DIR}/test/dclkfifolut/src/bin2gray.v
      ${CMAKE_CURRENT_SOURCE_DIR}/test/dclkfifolut/src/gray2bin.v)
    set(_dclkfifo_harness
      ${CMAKE_CURRENT_SOURCE_DIR}/test/dclkfifolut/cosim/test_dclkfifolut.cpp)

    add_cosim_test(
      NAME test_cosim_dclkfifolut_dut
      TOP_MODULE dclkfifolut
      NO_VERIFLAT
      VERILOG_SOURCES ${_dclkfifo_sources}
      HARNESS ${_dclkfifo_harness}
    )
    add_cosim_test(
      NAME test_cosim_dclkfifolut_flat_inlined
      TOP_MODULE dclkfifolut
      VERILOG_SOURCES ${_dclkfifo_sources}
      HARNESS ${_dclkfifo_harness}
    )
    add_cosim_test(
      NAME test_cosim_dclkfifolut_flat_keep_fifo_width
      TOP_MODULE dclkfifolut
      VERIFLAT_ARGS -p "{FIFO_WIDTH:}"
      VERILOG_SOURCES ${_dclkfifo_sources}
      HARNESS ${_dclkfifo_harness}
    )

    # hynoc_5p — three cosim variants mirror the legacy iverilog surface
    # (modulo veriobf):
    #   * _dut          — original hierarchical DUT, no veriflat
    #   * _flat_inlined — veriflat with all parameters inlined (project0/1)
    #   * _flat_payload — veriflat keeping PAYLOAD_WIDTH/FLIT_WIDTH params
    #                     (project2/3)
    # All three share the same topology wrapper + noc_traffic kit harness.
    set(_hynoc_src ${CMAKE_CURRENT_SOURCE_DIR}/test/hynoc_5p/src)
    set(_hynoc_cosim ${CMAKE_CURRENT_SOURCE_DIR}/test/hynoc_5p/cosim)
    add_library(hynoc_noc_traffic STATIC ${_hynoc_cosim}/kit/noc_traffic.cpp)
    target_include_directories(hynoc_noc_traffic PUBLIC ${_hynoc_cosim}/kit)

    set(_hynoc_dut_sources
      ${_hynoc_src}/hynoc_router_5p.v
      ${_hynoc_src}/hynoc_router_base.v
      ${_hynoc_src}/hynoc_egress.v
      ${_hynoc_src}/hynoc_ingress.v
      ${_hynoc_src}/hynoc_ingress_routing_mcast.v
      ${_hynoc_src}/hynoc_ingress_routing_ucast.v
      ${_hynoc_src}/hynoc_prra.v
      ${_hynoc_src}/prra_lut.v)

    set(_hynoc_topology_sources
      ${_hynoc_cosim}/topology.v
      ${_hynoc_src}/hynoc_local_interface.v
      ${_hynoc_src}/dclkfifolut.v
      ${_hynoc_src}/sclkfifolut.v
      ${_hynoc_src}/bin2gray.v
      ${_hynoc_src}/gray2bin.v)

    add_cosim_test(
      NAME test_cosim_hynoc_router_5p_dut
      TOP_MODULE hynoc_router_5p
      VERILATOR_TOP hynoc_topology
      NO_VERIFLAT
      VERILATOR_ARGS -I${_hynoc_src}
      VERILOG_SOURCES ${_hynoc_dut_sources}
      VERILATOR_EXTRA_SOURCES ${_hynoc_topology_sources}
      HARNESS ${_hynoc_cosim}/test_hynoc_router_5p.cpp
      EXTRA_LINK_LIBS hynoc_noc_traffic
    )

    add_cosim_test(
      NAME test_cosim_hynoc_router_5p_flat_inlined
      TOP_MODULE hynoc_router_5p
      VERILATOR_TOP hynoc_topology
      VERIFLAT_ARGS -I ${_hynoc_src}
      VERILOG_SOURCES ${_hynoc_dut_sources}
      VERILATOR_EXTRA_SOURCES ${_hynoc_topology_sources}
      HARNESS ${_hynoc_cosim}/test_hynoc_router_5p.cpp
      EXTRA_LINK_LIBS hynoc_noc_traffic
    )

    add_cosim_test(
      NAME test_cosim_hynoc_router_5p_flat_payload
      TOP_MODULE hynoc_router_5p
      VERILATOR_TOP hynoc_topology
      VERIFLAT_ARGS -I ${_hynoc_src} -p "{PAYLOAD_WIDTH: null, FLIT_WIDTH: null}"
      VERILOG_SOURCES ${_hynoc_dut_sources}
      VERILATOR_EXTRA_SOURCES ${_hynoc_topology_sources}
      HARNESS ${_hynoc_cosim}/test_hynoc_router_5p.cpp
      EXTRA_LINK_LIBS hynoc_noc_traffic
    )

    # Interface-based valid/ready handshake (ADR-0008): interface elaboration
    # through veriflat vs verilator's native interface support.
    set(_iface_hs_sources
      ${CMAKE_CURRENT_SOURCE_DIR}/test/iface_handshake/src/iface_handshake.sv)
    set(_iface_hs_harness
      ${CMAKE_CURRENT_SOURCE_DIR}/test/iface_handshake/cosim/test_iface_handshake.cpp)

    add_cosim_test(
      NAME test_cosim_iface_handshake_dut
      TOP_MODULE iface_handshake
      NO_VERIFLAT
      VERILOG_SOURCES ${_iface_hs_sources}
      HARNESS ${_iface_hs_harness}
    )
    add_cosim_test(
      NAME test_cosim_iface_handshake_flat
      TOP_MODULE iface_handshake
      VERIFLAT_ARGS --sv
      VERILOG_SOURCES ${_iface_hs_sources}
      HARNESS ${_iface_hs_harness}
    )

    # parmem3 — 3-bank prime-interleaved parallel memory (CRT addressing,
    # dual load/store pair + linear side-B port); single-file testcase
    # with its dpmemrf bank folded in. Exercises parenthesized size casts,
    # compound assignments in constant functions, and same-named
    # conditional-generate arms.
    set(_parmem3_sources
      ${CMAKE_CURRENT_SOURCE_DIR}/test/parmem3/src/parmem3.sv)
    set(_parmem3_harness
      ${CMAKE_CURRENT_SOURCE_DIR}/test/parmem3/cosim/test_parmem3.cpp)

    add_cosim_test(
      NAME test_cosim_parmem3_dut
      TOP_MODULE parmem3
      NO_VERIFLAT
      VERILOG_SOURCES ${_parmem3_sources}
      HARNESS ${_parmem3_harness}
    )
    add_cosim_test(
      NAME test_cosim_parmem3_flat
      TOP_MODULE parmem3
      VERIFLAT_ARGS --sv
      VERILOG_SOURCES ${_parmem3_sources}
      HARNESS ${_parmem3_harness}
    )

    set(_type_param_pipe_sources
      ${CMAKE_CURRENT_SOURCE_DIR}/test/type_param_pipe/src/type_param_pipe.sv)
    set(_type_param_pipe_harness
      ${CMAKE_CURRENT_SOURCE_DIR}/test/type_param_pipe/cosim/test_type_param_pipe.cpp)

    add_cosim_test(
      NAME test_cosim_type_param_pipe_dut
      TOP_MODULE type_param_pipe
      NO_VERIFLAT
      VERILOG_SOURCES ${_type_param_pipe_sources}
      HARNESS ${_type_param_pipe_harness}
    )
    add_cosim_test(
      NAME test_cosim_type_param_pipe_flat
      TOP_MODULE type_param_pipe
      VERIFLAT_ARGS --sv
      VERILOG_SOURCES ${_type_param_pipe_sources}
      HARNESS ${_type_param_pipe_harness}
    )

    set(_struct_pipe_sources
      ${CMAKE_CURRENT_SOURCE_DIR}/test/struct_pipe/src/struct_pipe.sv)
    set(_struct_pipe_harness
      ${CMAKE_CURRENT_SOURCE_DIR}/test/struct_pipe/cosim/test_struct_pipe.cpp)

    add_cosim_test(
      NAME test_cosim_struct_pipe_dut
      TOP_MODULE struct_pipe
      NO_VERIFLAT
      VERILOG_SOURCES ${_struct_pipe_sources}
      HARNESS ${_struct_pipe_harness}
    )
    add_cosim_test(
      NAME test_cosim_struct_pipe_flat
      TOP_MODULE struct_pipe
      VERIFLAT_ARGS --sv
      VERILOG_SOURCES ${_struct_pipe_sources}
      HARNESS ${_struct_pipe_harness}
    )

    # The same names declared in every kind of scope (ADR-0030).
    set(_scope_names_sources
      ${CMAKE_CURRENT_SOURCE_DIR}/test/scope_names/src/scope_names.sv)
    set(_scope_names_harness
      ${CMAKE_CURRENT_SOURCE_DIR}/test/scope_names/cosim/test_scope_names.cpp)

    add_cosim_test(
      NAME test_cosim_scope_names_dut
      TOP_MODULE scope_names
      NO_VERIFLAT
      VERILOG_SOURCES ${_scope_names_sources}
      HARNESS ${_scope_names_harness}
    )
    add_cosim_test(
      NAME test_cosim_scope_names_flat
      TOP_MODULE scope_names
      VERIFLAT_ARGS --sv
      VERILOG_SOURCES ${_scope_names_sources}
      HARNESS ${_scope_names_harness}
    )

    # Names of a package that the scopes around them declare too.
    set(_scope_packages_sources
      ${CMAKE_CURRENT_SOURCE_DIR}/test/scope_packages/src/scope_packages.sv)
    set(_scope_packages_harness
      ${CMAKE_CURRENT_SOURCE_DIR}/test/scope_packages/cosim/test_scope_packages.cpp)

    add_cosim_test(
      NAME test_cosim_scope_packages_dut
      TOP_MODULE scope_packages
      NO_VERIFLAT
      VERILOG_SOURCES ${_scope_packages_sources}
      HARNESS ${_scope_packages_harness}
    )
    add_cosim_test(
      NAME test_cosim_scope_packages_flat
      TOP_MODULE scope_packages
      VERIFLAT_ARGS --sv
      VERILOG_SOURCES ${_scope_packages_sources}
      HARNESS ${_scope_packages_harness}
    )

    # A source and its flattened design in one bench, the first as the golden
    # model of the second.
    function(add_flat_sv_cosim name source bench top)
      set(_flat ${CMAKE_CURRENT_BINARY_DIR}/${name}_suffixed.v)
      add_custom_command(
        OUTPUT ${_flat}
        COMMAND $<TARGET_FILE:veriflat>
                --sv --top-module ${top} --suffix _flat
                --output ${_flat}
                --log ${CMAKE_CURRENT_BINARY_DIR}/${name}_suffixed.log
                ${source}
        DEPENDS veriflat ${source}
        COMMENT "veriflat ${name} (renamed _flat)"
        VERBATIM)
      add_sv_cosim_test(
        NAME test_cosim_${name}_svbench
        TOP_MODULE tb_${top}
        VERILOG_SOURCES ${source} ${_flat} ${bench}
        VERILATOR_ARGS -Wno-fatal -Wno-lint -Wno-style)
    endfunction()

    # One design for each way two scopes can declare the same name.
    add_flat_sv_cosim(scope_blocks
      ${CMAKE_CURRENT_SOURCE_DIR}/test/scope_blocks/src/scope_blocks.sv
      ${CMAKE_CURRENT_SOURCE_DIR}/test/scope_blocks/cosim/tb_scope_blocks.sv
      scope_blocks)

    # The index of a for loop read after it, and the loops whose body
    # assigns it, which stay as written (IEEE 1800-2017 §12.7.1).
    add_flat_sv_cosim(loop_index
      ${CMAKE_CURRENT_SOURCE_DIR}/test/loop_index/src/loop_index.sv
      ${CMAKE_CURRENT_SOURCE_DIR}/test/loop_index/cosim/tb_loop_index.sv
      loop_index)

    # Random designs that declare a few names in every kind of scope. The
    # seeds are fixed: the script writes the same designs everywhere.
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(_scope_random ${CMAKE_CURRENT_SOURCE_DIR}/test/scope_random/scope_random.py)
    foreach(_seed 1 2 3 4)
      set(_design ${CMAKE_CURRENT_BINARY_DIR}/scope_random_${_seed}.sv)
      set(_bench ${CMAKE_CURRENT_BINARY_DIR}/tb_scope_random_${_seed}.sv)
      add_custom_command(
        OUTPUT ${_design} ${_bench}
        COMMAND ${Python3_EXECUTABLE} ${_scope_random}
                --seed ${_seed} --modules 8 -o ${_design} --bench ${_bench}
        DEPENDS ${_scope_random}
        COMMENT "Random scopes, seed ${_seed}"
        VERBATIM)
      add_flat_sv_cosim(scope_random_${_seed} ${_design} ${_bench} scope_random)
    endforeach()

    # Random constant expressions that mix real and integral values, in each
    # place a value is received, checked against the value of the standard the
    # script computes (ADR-0029 §9). The places veriflat still gets wrong are
    # listed in the script, for these seeds.
    set(_real_random ${CMAKE_CURRENT_SOURCE_DIR}/test/real_random/real_random.py)
    foreach(_seed 1 2 3 5 16)
      set(_design ${CMAKE_CURRENT_BINARY_DIR}/real_random_${_seed}.sv)
      set(_bench ${CMAKE_CURRENT_BINARY_DIR}/tb_real_random_${_seed}.sv)
      add_custom_command(
        OUTPUT ${_design} ${_bench}
        COMMAND ${Python3_EXECUTABLE} ${_real_random}
                --seed ${_seed} -o ${_design} --bench ${_bench}
        DEPENDS ${_real_random}
        COMMENT "Random real constants, seed ${_seed}"
        VERBATIM)
      add_flat_sv_cosim(real_random_${_seed} ${_design} ${_bench} real_random)
    endforeach()

    # verilower differential cosim (ADR-0014 §11): the behavioural source is
    # the golden model — verilated under --timing, it runs as written — and
    # the lowered machine must match it at the constant offset of the reset
    # hold. Both tests share one expected trace.
    set(_straight_line_src
      ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/straight_line/src/straight_line.sv)
    set(_straight_line_lowered
      ${CMAKE_CURRENT_BINARY_DIR}/straight_line_lowered.v)

    add_custom_command(
      OUTPUT ${_straight_line_lowered}
      COMMAND $<TARGET_FILE:verilower>
              --sv
              --top-module straight_line
              --output ${_straight_line_lowered}
              --log ${CMAKE_CURRENT_BINARY_DIR}/straight_line_lowered.log
              ${_straight_line_src}
      DEPENDS verilower ${_straight_line_src}
      COMMENT "verilower straight_line"
      VERBATIM)

    add_cosim_test(
      NAME test_cosim_straight_line_beh
      TOP_MODULE straight_line
      NO_VERIFLAT
      VERILOG_SOURCES ${_straight_line_src}
      VERILATOR_ARGS --timing
      HARNESS
        ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/straight_line/cosim/test_straight_line_beh.cpp
    )
    add_cosim_test(
      NAME test_cosim_straight_line_lower
      TOP_MODULE straight_line
      NO_VERIFLAT
      VERILOG_SOURCES ${_straight_line_lowered}
      HARNESS
        ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/straight_line/cosim/test_straight_line_lower.cpp
    )

    # The same differential check as a pure-SV bench (verilator --binary
    # --timing): source and renamed verilower output side by side, one
    # testbench, the exit status carrying the verdict. The shape phases 5-6
    # register their protocol cosims in.
    add_verilower_sv_cosim(NAME straight_line)

    # The enable half of the §5.3 emission, differentially checked: the
    # reference honours `iff`, so en toggles irregularly against both models.
    add_verilower_sv_cosim(NAME enable_line)

    # The §4 path cover: an if/else fork with unequal arms, a cut-point-free
    # conditional inside a segment, and a no-default case with a fall-through
    # path — five input-pinned behavioural/lowered pairs so every edge runs.
    add_verilower_sv_cosim(NAME branch_line)

    # The §7 loops: the §7.3 wait-state self-loop taken and not taken, the
    # rolled countdown's first and last lap, and the captured non-constant
    # count entering and skipping (§11.2's back-edge coverage).
    add_verilower_sv_cosim(NAME count_line)

    # The index of an unrolled loop declared in the module and read after
    # the loop (§7.2, IEEE 1800-2017 §12.7.1): the iteration a break leaves,
    # the end value read past a later wait, the index of a task's loop.
    add_verilower_sv_cosim(NAME index_line)

    # The same, for an index declared in a generate loop: one per copy.
    add_verilower_sv_cosim(NAME index_gen)

    # The ADR's worked example, end to end (§2, §12 phase 6): the perpetual
    # A.1 transmitter — prologue, forever, wait-state, unrolled DATA group,
    # rolled baud countdowns, the back-to-back frame restart.
    add_verilower_sv_cosim(NAME rs232_tx)

    # The §8 receiver: continue as the protocol's error handling — the
    # mid-bit glitch and the framing-error drop — then recovery.
    add_verilower_sv_cosim(NAME rs232_rx)

    # Nested rolled repeats (§7.2, §15): one countdown per nesting depth —
    # the 2D-scan shape, the captured inner count entering and skipping.
    add_verilower_sv_cosim(NAME nested_line)

    # Mixed rolled nesting under jumps (§7.2, §8, §15): the countdown depth
    # threading through a counterless for layer, a captured count, and a
    # break abandoning inner laps with its commit coalesced.
    add_verilower_sv_cosim(NAME mixed_line)

    # §6.1 blocking temporaries under live data: the declared-width carry
    # corner (§11.6) through the materialized wires, alternating forever.
    add_verilower_sv_cosim(NAME temp_line)

    # §6.2 decoded outputs (ADR-0014 §12 phase 9): busy/done/sel through
    # the §7.3 wait-state, a fork-arrival tree, and the perpetual wrap —
    # the tracking-vs-holding window probed by the cycle-sampled bench.
    add_verilower_sv_cosim(NAME decode_line)

    # §6.2 output encoding (§12 phase 10): the same cycle-sampled bench
    # over a machine whose state bits ARE the outputs.
    add_verilower_sv_cosim(NAME decode_enc)

    # §7.4 task inlining (§12 phase 11): the Appendix-B byte write with
    # the LOW/HIGH halves as one task called per half-bit, two
    # back-to-back frames for §A.3's chaining case.
    add_verilower_sv_cosim(NAME i2c_line)

    # §7.4 package tasks: the sub-sequence lives in a package, so the
    # machine's signals travel through its formals only (IEEE §26.2) —
    # const ref clock, inout accumulator, input count, zero-skip frame.
    add_verilower_sv_cosim(NAME pkg_line)

    # §6.3 interface ports: the machine's whole boundary is an interface,
    # kept as it stands — a member read in a guard, one committed from a
    # task body, one carried as an input actual, one copied out under a
    # cut-point-free branch.
    add_verilower_sv_cosim(NAME iface_line)

    # ADR-0015 §5.1 interface subroutine calls: the handshake helper lives
    # in the interface and the machine calls it through the port, twice —
    # spliced, inlined per site, the waits clocking on the bus's own clock.
    add_verilower_sv_cosim(NAME iface_call)

    # §7.4 default arguments and early return: the task's default fills
    # the omitted actual and `if (abort) return;` jumps to the body's end
    # (IEEE §13.5.3, §13.3 — both measured).
    add_verilower_sv_cosim(NAME ret_line)

    # §7.4 copy-in: an actual takes its formal's width and sign at the
    # call, a constant one — a literal or an expression of an unrolled
    # loop index — substituting with no register (IEEE §13.5). The source
    # mixes widths on purpose.
    add_verilower_sv_cosim(NAME arg_line VERILATOR_ARGS -Wno-WIDTHEXPAND -Wno-WIDTHTRUNC)

    # A `<=` to a select of a register (ADR-0014 §6.4): bit, part and
    # indexed part selects and an array element, with constant, unrolled
    # and signal indexes, and a register with no reset value assigned by
    # selects alone.
    add_verilower_sv_cosim(NAME part_line VERILATOR_ARGS -Wno-WIDTHEXPAND -Wno-WIDTHTRUNC)

    # Two commits to one register in one cycle (ADR-0014 §6): the last one
    # takes effect, two calls of a task that follow one another included.
    add_verilower_sv_cosim(NAME commit_line)

    # The statements copied as written (ADR-0014 §6.5, §9): system tasks,
    # assertions, a static function, other drivers on other bits.
    add_verilower_sv_cosim(NAME verbatim_line)

    # The system tasks before the first wait, the time in an assigned value,
    # the assertions whose action waits or jumps (ADR-0014 §5.1, §6.5).
    add_verilower_sv_cosim(NAME systask_line)

    # A decoded output read in the segment that assigns it (ADR-0014 §6.1,
    # §6.2): the readers take the value at the output's declared width and
    # sign, a sum that carries and a narrower signed value included.
    add_verilower_sv_cosim(NAME decode_read VERILATOR_ARGS -Wno-WIDTHEXPAND -Wno-WIDTHTRUNC
                           -Wno-UNUSEDSIGNAL)

    # A constant through the formals of nested tasks (ADR-0014 §7.4): the
    # same value at every width it crosses, with no capture register,
    # beside a formal a nested copy-out makes a register.
    add_verilower_sv_cosim(NAME task_const VERILATOR_ARGS -Wno-WIDTHEXPAND -Wno-WIDTHTRUNC
                           -Wno-UNUSEDSIGNAL)

    # The names a task takes from the module, in its body and in a default
    # argument value, under a formal, a local and a loop index of the
    # calling task (ADR-0014 §7.4, IEEE 1800-2017 §13.5.3).
    add_verilower_sv_cosim(NAME task_scope VERILATOR_ARGS -Wno-WIDTHEXPAND -Wno-WIDTHTRUNC
                           -Wno-UNUSEDSIGNAL -Wno-VARHIDDEN)

    # The type of a local of a task that reads an argument of the task
    # (ADR-0030 §5, IEEE 1800-2017 §20.6.2, §20.7).
    add_verilower_sv_cosim(NAME task_types VERILATOR_ARGS -Wno-WIDTHEXPAND -Wno-WIDTHTRUNC
                           -Wno-UNUSEDSIGNAL -Wno-VARHIDDEN)

    # The locals and the labels of a statement that several states hold
    # (ADR-0030 §3 §4, IEEE 1800-2017 §6.21).
    add_verilower_sv_cosim(NAME state_copies VERILATOR_ARGS -Wno-WIDTHEXPAND -Wno-WIDTHTRUNC
                           -Wno-UNUSEDSIGNAL)

    # The in-flattener slot (ADR-0014 §10.3): veriflat --fsm compiles one
    # marked module instantiated twice with different parameters — the
    # shape a per-module verilower run cannot compile (§15) — each
    # instance's machine at its own N.
    add_verilower_sv_cosim(NAME fsm_flat TOOL veriflat TOOL_ARGS --fsm)

    # A production RMII MAC receiver, three ways: the behavioural rewrite
    # against its verilower output AND against the pre-existing
    # three-process implementation it was rewritten from — an independent
    # reference, not a transcription (§1, §11).
    add_verilower_sv_cosim(NAME rmii_mac_rx
                           EXTRA_SOURCES
                           ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/rmii_mac_rx/cosim/rmii_mac_rx_ref.sv)

    # --fsm-merge (ADR-0014 §10.4): a machine with equivalent states folded
    # must not be told from its source. One design made of handshake waits,
    # then benches above run again on the merged machine — forks, rolled
    # loops, decoded outputs and the output encoding, interface calls, the
    # protocols, and the flattener's slot.
    add_verilower_sv_cosim(NAME merge_line TOOL_ARGS --fsm-merge)
    foreach(_design branch_line count_line decode_line decode_enc iface_call i2c_line rs232_rx)
        add_verilower_sv_cosim(NAME ${_design} VARIANT merge TOOL_ARGS --fsm-merge)
    endforeach()
    add_verilower_sv_cosim(NAME rmii_mac_rx VARIANT merge TOOL_ARGS --fsm-merge
                           EXTRA_SOURCES
                           ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/rmii_mac_rx/cosim/rmii_mac_rx_ref.sv)
    add_verilower_sv_cosim(NAME fsm_flat VARIANT merge TOOL veriflat TOOL_ARGS --fsm --fsm-merge)

    # A do-while (ADR-0031): merge_line with every handshake written
    # `do @(posedge clk); while (!valid);`, one state each without merging:
    # 9 states, where merge_line has 15 (8 once merged, which also folds
    # its last state into its first).
    add_verilower_sv_cosim(NAME do_while_line)
    add_test(NAME test_fsm_do_while_state_count
             COMMAND sh -c "$<TARGET_FILE:verilower> --sv -t do_while_line \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/do_while_line.v ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/do_while_line/src/do_while_line.sv \
                     && test \"$(grep -c '\"lines\"' ${CMAKE_CURRENT_BINARY_DIR}/do_while_line.v.fsm.json)\" = 9")
    set_tests_properties(test_fsm_do_while_state_count PROPERTIES LABELS unittest)

    # The state map of a merged machine: fewer states, each listing every
    # source line it stands for. Off by default, and refused by veriflat
    # without --fsm, where no machine would be compiled.
    add_test(NAME test_fsm_merge_state_map
             COMMAND sh -c "$<TARGET_FILE:verilower> --sv -t merge_line \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/merge_off.v ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/merge_line/src/merge_line.sv \
                     && test \"$(grep -c '\"lines\"' ${CMAKE_CURRENT_BINARY_DIR}/merge_off.v.fsm.json)\" = 15 \
                     && $<TARGET_FILE:verilower> --sv --fsm-merge -t merge_line \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/merge_on.v ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/merge_line/src/merge_line.sv \
                     && test \"$(grep -c '\"lines\"' ${CMAKE_CURRENT_BINARY_DIR}/merge_on.v.fsm.json)\" = 8 \
                     && grep -q '\"line\": 23, \"lines\": \\[23, 39\\]' ${CMAKE_CURRENT_BINARY_DIR}/merge_on.v.fsm.json")
    set_tests_properties(test_fsm_merge_state_map PROPERTIES LABELS unittest)
    add_test(NAME test_veriflat_fsm_merge_needs_fsm
             COMMAND sh -c "! $<TARGET_FILE:veriflat> --sv --fsm-merge -t merge_line \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/merge_flat.v --log ${CMAKE_CURRENT_BINARY_DIR}/merge_flat.log \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/merge_line/src/merge_line.sv \
                     && grep -q -- '--fsm-merge needs --fsm' ${CMAKE_CURRENT_BINARY_DIR}/merge_flat.log")
    set_tests_properties(test_veriflat_fsm_merge_needs_fsm PROPERTIES LABELS unittest)

    # The state registers carry the attributes given, two machines flattened
    # together included, and none by default (ADR-0014 §10). A malformed
    # list is refused.
    add_test(NAME test_fsm_state_attribute
             COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/test/cli/state_attribute.sh
                     $<TARGET_FILE:verilower> $<TARGET_FILE:veriflat>
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/fsm_flat/src/fsm_flat.sv
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/decode_enc/src/decode_enc.sv
                     ${CMAKE_CURRENT_BINARY_DIR}/state_attribute)
    set_tests_properties(test_fsm_state_attribute PROPERTIES LABELS unittest)

    # The §10.2 state map and its graphviz view on the ADR's own example:
    # the JSON carries the labelled names and the reset contract, the dot
    # marks the entry with a double circle — and keeps the edges bare of
    # register updates unless asked.
    add_test(NAME test_fsm_state_map
             COMMAND sh -c "$<TARGET_FILE:verilower> --sv -t rs232_tx \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/rs232_map.v \
                     --state-map ${CMAKE_CURRENT_BINARY_DIR}/rs232_map.json \
                     --fsm-dot ${CMAKE_CURRENT_BINARY_DIR}/rs232_map.dot \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/rs232_tx/src/rs232_tx.sv \
                     && grep -q '__fsm_WAIT_SEND' ${CMAKE_CURRENT_BINARY_DIR}/rs232_map.json \
                     && grep -q '\"registers\": \\[\"tx\", \"busy\", \"__fsm_state\"\\]' \
                        ${CMAKE_CURRENT_BINARY_DIR}/rs232_map.json \
                     && grep -q 'doublecircle' ${CMAKE_CURRENT_BINARY_DIR}/rs232_map.dot \
                     && ! grep -q 'busy <=' ${CMAKE_CURRENT_BINARY_DIR}/rs232_map.dot")
    set_tests_properties(test_fsm_state_map PROPERTIES LABELS unittest)

    # An explicitly requested --state-map is written even when no process
    # was compiled: a consumer opening the promised path must not fail.
    add_test(NAME test_fsm_state_map_empty
             COMMAND sh -c "$<TARGET_FILE:verilower> --sv -t plain \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/plain_map.v \
                     --state-map ${CMAKE_CURRENT_BINARY_DIR}/plain_map.json \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/plain/src/plain.sv \
                     && test -f ${CMAKE_CURRENT_BINARY_DIR}/plain_map.json")
    set_tests_properties(test_fsm_state_map_empty PROPERTIES LABELS unittest)

    # Two marked processes: distinct ordinal prefixes, two entries in the
    # JSON, and one digraph holding two cluster subgraphs — a single
    # graphviz invocation renders the whole machine set.
    add_test(NAME test_fsm_state_map_dual
             COMMAND sh -c "$<TARGET_FILE:verilower> --sv -t dual \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/dual_map.v \
                     --state-map ${CMAKE_CURRENT_BINARY_DIR}/dual_map.json \
                     --fsm-dot ${CMAKE_CURRENT_BINARY_DIR}/dual_map.dot \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/dual/src/dual.sv \
                     && grep -q '__fsm0_state' ${CMAKE_CURRENT_BINARY_DIR}/dual_map.json \
                     && grep -q '__fsm1_state' ${CMAKE_CURRENT_BINARY_DIR}/dual_map.json \
                     && test \"$(grep -c '^digraph' ${CMAKE_CURRENT_BINARY_DIR}/dual_map.dot)\" = 1 \
                     && test \"$(grep -c 'subgraph' ${CMAKE_CURRENT_BINARY_DIR}/dual_map.dot)\" = 2")
    set_tests_properties(test_fsm_state_map_dual PROPERTIES LABELS unittest)

    # --param-map parameterizes the top from the command line, veriflat-style:
    # an override re-sizes the machine (the repeat(N) countdown), a kept
    # parameter survives as a parameter of the output while only the datapath
    # reads it, and one the machine's structure depends on fails loudly
    # (§7.2) rather than compile a silently different machine.
    add_test(NAME test_fsm_param_map
             COMMAND sh -c "$<TARGET_FILE:verilower> --sv -t param_line -p '{N: 6, SEED:}' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/param_line.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/param_line/src/param_line.sv \
                     && grep -q \"__fsm_cnt <= 3'd5\" ${CMAKE_CURRENT_BINARY_DIR}/param_line.v \
                     && grep -q 'parameter logic \\[7:0\\] SEED' ${CMAKE_CURRENT_BINARY_DIR}/param_line.v \
                     && ! grep -q 'parameter int N' ${CMAKE_CURRENT_BINARY_DIR}/param_line.v \
                     && ! $<TARGET_FILE:verilower> --sv -t param_line -p '{N:}' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/param_line_keep.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/param_line/src/param_line.sv")
    set_tests_properties(test_fsm_param_map PROPERTIES LABELS unittest)

    # The same map through veriflat: an override folds into the flattened
    # module (N=6 re-sizes the [N-1:0] ports), a kept parameter survives
    # with its symbolic uses intact — the two tools share one contract.
    add_test(NAME test_flat_param_map
             COMMAND sh -c "$<TARGET_FILE:veriflat> --sv -t flat_param -p '{N: 6, SEED:}' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/flat_param.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/flat_param/src/flat_param.sv \
                     && grep -q 'logic \\[5:0\\] q' ${CMAKE_CURRENT_BINARY_DIR}/flat_param.v \
                     && grep -q 'parameter logic \\[7:0\\] SEED' ${CMAKE_CURRENT_BINARY_DIR}/flat_param.v \
                     && grep -q 'SEED\\[5:0\\]' ${CMAKE_CURRENT_BINARY_DIR}/flat_param.v \
                     && ! grep -q 'parameter int N' ${CMAKE_CURRENT_BINARY_DIR}/flat_param.v")
    set_tests_properties(test_flat_param_map PROPERTIES LABELS unittest)

    # A syntax error in the map says what it is, and that it is in the map.
    add_test(NAME test_param_map_syntax_error
             COMMAND sh -c "! $<TARGET_FILE:veriflat> --sv -t flat_param -p '{N: 6 +}' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/flat_param_bad.v --log ${CMAKE_CURRENT_BINARY_DIR}/flat_param_bad.log \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/flat_param/src/flat_param.sv \
                     && grep -q 'in file \"--param-map\", line 1: syntax error' ${CMAKE_CURRENT_BINARY_DIR}/flat_param_bad.log")
    set_tests_properties(test_param_map_syntax_error PROPERTIES LABELS unittest)

    # A --sv map value is SystemVerilog too: '1 (YAML "\x271") overrides the
    # 8-bit SEED with all ones, sized to SEED before it is selected.
    add_test(NAME test_flat_param_map_unbased
             COMMAND sh -c "$<TARGET_FILE:veriflat> --sv -t flat_param -p '{SEED: \"\\x271\"}' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/flat_param_unbased.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/flat_param/src/flat_param.sv \
                     && grep -q \"q <= d ^ 4'hf;\" ${CMAKE_CURRENT_BINARY_DIR}/flat_param_unbased.v")
    set_tests_properties(test_flat_param_map_unbased PROPERTIES LABELS unittest)

    # veriflat --fsm resolves each instance with its own parameters before
    # the FSM slot: two instantiations of one marked module get separately
    # sized machines (N=3 -> a 2-bit countdown from 2'd2, N=6 -> a 3-bit
    # one from 3'd5) and no behavioural initial survives. Without --fsm the
    # marked processes flatten as-is and the log says so (ADR-0014 §2).
    add_test(NAME test_fsm_flat
             COMMAND sh -c "$<TARGET_FILE:veriflat> --sv --fsm -t fsm_flat \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/fsm_flat_flat.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/fsm_flat/src/fsm_flat.sv \
                     && grep -q \"u_fast___fsm_cnt <= 2'd2\" ${CMAKE_CURRENT_BINARY_DIR}/fsm_flat_flat.v \
                     && grep -q \"u_slow___fsm_cnt <= 3'd5\" ${CMAKE_CURRENT_BINARY_DIR}/fsm_flat_flat.v \
                     && ! grep -q 'initial' ${CMAKE_CURRENT_BINARY_DIR}/fsm_flat_flat.v \
                     && $<TARGET_FILE:veriflat> --sv -t fsm_flat \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/fsm_flat_nofsm.v \
                     --log ${CMAKE_CURRENT_BINARY_DIR}/fsm_flat_nofsm.log \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/fsm_flat/src/fsm_flat.sv \
                     && grep -q 'pass --fsm' ${CMAKE_CURRENT_BINARY_DIR}/fsm_flat_nofsm.log \
                     && grep -q 'initial' ${CMAKE_CURRENT_BINARY_DIR}/fsm_flat_nofsm.v \
                     && grep -q 'veriparse_fsm' ${CMAKE_CURRENT_BINARY_DIR}/fsm_flat_nofsm.v")
    set_tests_properties(test_fsm_flat PROPERTIES LABELS unittest)

    # The mark is never skipped in silence (ADR-0014 §2), including the
    # corners: a mark nested in a generate block still draws the no---fsm
    # note, and under --fsm a marked module the top never instantiates
    # draws a warning naming its own run.
    add_test(NAME test_fsm_mark_notes
             COMMAND sh -c "$<TARGET_FILE:veriflat> --sv -t mark_notes \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/mark_notes_nofsm.v \
                     --log ${CMAKE_CURRENT_BINARY_DIR}/mark_notes_nofsm.log \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/mark_notes/src/mark_notes.sv \
                     && grep -q 'pass --fsm' ${CMAKE_CURRENT_BINARY_DIR}/mark_notes_nofsm.log \
                     && $<TARGET_FILE:veriflat> --sv --fsm -t mark_notes \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/mark_notes_fsm.v \
                     --log ${CMAKE_CURRENT_BINARY_DIR}/mark_notes_fsm.log \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/mark_notes/src/mark_notes.sv \
                     && grep -q 'not instantiated' ${CMAKE_CURRENT_BINARY_DIR}/mark_notes_fsm.log")
    set_tests_properties(test_fsm_mark_notes PROPERTIES LABELS unittest)

    # The synthesizable-subset rules in force today are mode-independent
    # (virtual interfaces), so --fsm must not skip the input verdict:
    # deadcode-during-flatten can prune the offending declaration before
    # any output-side check would see it.
    add_test(NAME test_fsm_virtual_iface
             COMMAND sh -c "! $<TARGET_FILE:veriflat> --sv --fsm -d \
                     -t synthesizable_check_virtual0 \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/fsm_virtual.v \
                     ${CMAKE_SOURCE_DIR}/lib/test/passes/analysis/testcases/synthesizable_check_virtual0.sv")
    set_tests_properties(test_fsm_virtual_iface PROPERTIES LABELS unittest)

    # The flattened module must be self-contained (ADR-0021): a name that
    # nothing declares fails the run, with the reason logged, and no output
    # file is written for another tool to trip on.
    add_test(NAME test_veriflat_output_check
             COMMAND sh -c "rm -f ${CMAKE_CURRENT_BINARY_DIR}/output_check.sv \
                     && ! $<TARGET_FILE:veriflat> --sv -t output_check_undeclared0 \
                     --log ${CMAKE_CURRENT_BINARY_DIR}/output_check.log \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/output_check.sv \
                     ${CMAKE_SOURCE_DIR}/lib/test/passes/analysis/testcases/output_check_undeclared0.sv \
                     && grep -q \"'nowhere' is not declared in the output\" ${CMAKE_CURRENT_BINARY_DIR}/output_check.log \
                     && ! test -e ${CMAKE_CURRENT_BINARY_DIR}/output_check.sv")
    set_tests_properties(test_veriflat_output_check PROPERTIES LABELS unittest)

    # A `disable` of a named block that is dissolved into the enclosing one
    # has no target left: the run fails and names the statement.
    add_test(NAME test_veriflat_disable_dissolved_block
             COMMAND sh -c "rm -f ${CMAKE_CURRENT_BINARY_DIR}/output_check_disable.sv \
                     && ! $<TARGET_FILE:veriflat> --sv -t output_check_disable0 \
                     --log ${CMAKE_CURRENT_BINARY_DIR}/output_check_disable.log \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/output_check_disable.sv \
                     ${CMAKE_SOURCE_DIR}/lib/test/passes/analysis/testcases/output_check_disable0.sv \
                     && grep -q \"disable of 'blk': no block or task of that name\" ${CMAKE_CURRENT_BINARY_DIR}/output_check_disable.log \
                     && ! test -e ${CMAKE_CURRENT_BINARY_DIR}/output_check_disable.sv")
    set_tests_properties(test_veriflat_disable_dissolved_block PROPERTIES LABELS unittest)

    # A parameter map failure is never silent: malformed YAML, a sequence
    # instead of a map, a non-scalar value, a value the Verilog parser
    # refuses, and a name the top module does not declare each exit
    # non-zero — the last two would otherwise compile a silently
    # default-parameterized design.
    add_test(NAME test_param_map_errors
             COMMAND sh -c "! $<TARGET_FILE:veriflat> --sv -t flat_param -p '{N: ' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/param_err.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/flat_param/src/flat_param.sv \
                     && ! $<TARGET_FILE:veriflat> --sv -t flat_param -p '[1, 2]' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/param_err.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/flat_param/src/flat_param.sv \
                     && ! $<TARGET_FILE:verilower> --sv -t param_line -p '{N: [1, 2]}' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/param_err.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/param_line/src/param_line.sv \
                     && ! $<TARGET_FILE:veriflat> --sv -t flat_param -p '{N: 5px}' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/param_err.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/flat_param/src/flat_param.sv \
                     && ! $<TARGET_FILE:veriflat> --sv -t flat_param -p '{BAD: 1}' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/param_err.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/flat_param/src/flat_param.sv \
                     && ! $<TARGET_FILE:verilower> --sv -t param_line -p '{n: 6}' \
                     -o ${CMAKE_CURRENT_BINARY_DIR}/param_err.v \
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/param_line/src/param_line.sv")
    set_tests_properties(test_param_map_errors PROPERTIES LABELS unittest)

    # §5.3 is normative on synthesis: the sync reset stays outside the clock
    # enable, which the flop primitive already provides — through yosys the
    # flops are $sdffe, never the fabric-costing $sdffce. Skipped when yosys
    # is absent or predates opt_dff's $sdffe extraction (0.10).
    find_program(YOSYS_BIN yosys HINTS ${VERILATOR_ROOT}/../../bin)
    set(_yosys_version "")
    if(YOSYS_BIN)
      execute_process(COMMAND ${YOSYS_BIN} -V
                      OUTPUT_VARIABLE _yosys_version_line
                      OUTPUT_STRIP_TRAILING_WHITESPACE)
      string(REGEX MATCH "[0-9]+\\.[0-9]+" _yosys_version "${_yosys_version_line}")
    endif()
    if(NOT YOSYS_BIN)
      message(STATUS "Veriparse Apps: yosys not found, skipping the synthesis check")
    elseif(_yosys_version VERSION_LESS 0.10)
      message(STATUS "Veriparse Apps: yosys ${_yosys_version} < 0.10 "
                     "(opt_dff yields no $sdffe), skipping the synthesis check")
    else()
      add_test(NAME test_synth_enable_line
               COMMAND ${YOSYS_BIN} -q -p
                 "read_verilog -sv ${enable_line_LOWERED_V}; proc; opt_clean; opt_dff; select -assert-any t:$sdffe; select -assert-none t:$sdffce")
      set_tests_properties(test_synth_enable_line PROPERTIES LABELS "cosim")
    endif()
  endif()

  # An output file that cannot be written -- here, in a directory that does
  # not exist -- is an error: every file a tool is asked to write must exit 1
  # with a message, never 0 with no file. Exit code 1 exactly, so a crash
  # does not pass; each tool is also run with a writable path, so a failure
  # for another reason (an option, a parse error) cannot pass either. A run
  # that fails replaces none of its files: verilower failing on its state
  # map leaves an existing -o file as it was.
  set(_cli_plain ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/plain/src/plain.sv)
  set(_cli_dir ${CMAKE_CURRENT_BINARY_DIR}/cli_output)
  set(_cli_nodir ${_cli_dir}/no_such_dir)
  add_test(NAME test_cli_unwritable_output
           COMMAND sh -c "rm -rf ${_cli_dir} && mkdir ${_cli_dir}; \
                   fails() { \"$@\" > /dev/null 2>&1; test $? -eq 1; }; \
                   writes() { out=$1; shift; \"$@\" > /dev/null 2>&1 && test -s $out; }; \
                   fails $<TARGET_FILE:verilower> --sv -t plain -o ${_cli_nodir}/out.v ${_cli_plain} \
                   && fails $<TARGET_FILE:verilower> --sv -t plain -o ${_cli_dir}/lower.v \
                      --state-map ${_cli_nodir}/plain.json ${_cli_plain} \
                   && fails $<TARGET_FILE:verilower> --sv -t plain -o ${_cli_dir}/lower.v \
                      --fsm-dot ${_cli_nodir}/plain.dot ${_cli_plain} \
                   && test ! -e ${_cli_dir}/lower.v \
                   && writes ${_cli_dir}/lower.v $<TARGET_FILE:verilower> --sv -t plain \
                      -o ${_cli_dir}/lower.v --state-map ${_cli_dir}/plain.json \
                      --fsm-dot ${_cli_dir}/plain.dot ${_cli_plain} \
                   && test -s ${_cli_dir}/plain.json && test -s ${_cli_dir}/plain.dot \
                   && echo kept > ${_cli_dir}/lower.v \
                   && fails $<TARGET_FILE:verilower> --sv -t plain -o ${_cli_dir}/lower.v \
                      --state-map ${_cli_nodir}/plain.json ${_cli_plain} \
                   && test \"$(cat ${_cli_dir}/lower.v)\" = kept \
                   && fails $<TARGET_FILE:veriflat> --sv -t plain -o ${_cli_nodir}/out.v ${_cli_plain} \
                   && writes ${_cli_dir}/flat.v $<TARGET_FILE:veriflat> --sv -t plain \
                      -o ${_cli_dir}/flat.v ${_cli_plain} \
                   && fails $<TARGET_FILE:veriobf> --sv -o ${_cli_nodir}/out.v ${_cli_plain} \
                   && writes ${_cli_dir}/obf.v $<TARGET_FILE:veriobf> --sv -o ${_cli_dir}/obf.v ${_cli_plain} \
                   && fails $<TARGET_FILE:veridump> --sv -o ${_cli_nodir}/out.yaml ${_cli_plain} \
                   && writes ${_cli_dir}/dump.yaml $<TARGET_FILE:veridump> --sv \
                      -o ${_cli_dir}/dump.yaml ${_cli_plain} \
                   && fails $<TARGET_FILE:veridump> --sv -f dot -o ${_cli_nodir}/out.dot ${_cli_plain} \
                   && writes ${_cli_dir}/dump.dot $<TARGET_FILE:veridump> --sv -f dot \
                      -o ${_cli_dir}/dump.dot ${_cli_plain} \
                   && grep -q '^digraph G {' ${_cli_dir}/dump.dot \
                   && fails $<TARGET_FILE:veripp> -o ${_cli_nodir}/out.v ${_cli_plain} \
                   && writes ${_cli_dir}/pp.v $<TARGET_FILE:veripp> -o ${_cli_dir}/pp.v ${_cli_plain} \
                   && test ! -e ${_cli_nodir}")
  set_tests_properties(test_cli_unwritable_output PROPERTIES LABELS unittest)

  # --max-unroll-iterations caps the iterations of an unrolled loop: a loop
  # of eight is unrolled by default, left as written under a cap of four
  # with a warning that gives the cap, and unrolled again at a cap of eight.
  # A value that is no number, or below one, is a command line error. verilower has the
  # same option.
  set(_cli_unroll ${CMAKE_CURRENT_SOURCE_DIR}/test/cli/unroll_limit.sv)
  set(_cli_unroll_dir ${CMAKE_CURRENT_BINARY_DIR}/cli_unroll)
  add_test(NAME test_cli_max_unroll_iterations
           COMMAND sh -c "rm -rf ${_cli_unroll_dir} && mkdir ${_cli_unroll_dir} && cd ${_cli_unroll_dir} \
                   && flat() { out=$1; shift; $<TARGET_FILE:veriflat> --sv -t unroll_limit --log $out.log -o $out \"$@\" ${_cli_unroll}; } \
                   && flat default.sv && grep -q 'y\\[7\\] = a\\[0\\]' default.sv && ! grep -q 'for' default.sv \
                   && flat capped.sv --max-unroll-iterations 4 && grep -q 'for' capped.sv \
                   && grep -q 'unroll limit of 4 iterations' capped.sv.log \
                   && flat exact.sv --max-unroll-iterations 8 && ! grep -q 'for' exact.sv \
                   && ! flat bad.sv --max-unroll-iterations many 2> /dev/null \
                   && ! flat zero.sv --max-unroll-iterations 0 && ! test -e zero.sv \
                   && ! flat negative.sv --max-unroll-iterations -1 2> /dev/null && ! test -e negative.sv \
                   && lower() { out=$1; shift; $<TARGET_FILE:verilower> --sv -t unroll_limit --log $out.log -o $out \"$@\" ${_cli_unroll}; } \
                   && lower lower_default.sv && ! grep -q 'for' lower_default.sv \
                   && lower lower_capped.sv --max-unroll-iterations 4 && grep -q 'for' lower_capped.sv \
                   && grep -q 'unroll limit of 4 iterations' lower_capped.sv.log")
  set_tests_properties(test_cli_max_unroll_iterations PROPERTIES LABELS unittest)

  # Function calls with constant arguments (ADR-0028): a static function is
  # evaluated, one that reads what an earlier call left is not; a recursion
  # that ends on `?:`, `&&` or `||` ends; one without an end is refused with
  # one error for each time the call is tried, and the tool ends normally.
  set(_cli_functions ${CMAKE_CURRENT_SOURCE_DIR}/test/cli/constant_functions.v)
  set(_cli_functions_dir ${CMAKE_CURRENT_BINARY_DIR}/cli_functions)
  add_test(NAME test_cli_constant_functions
           COMMAND sh -c "rm -rf ${_cli_functions_dir} && mkdir ${_cli_functions_dir} && cd ${_cli_functions_dir} \
                   && $<TARGET_FILE:veriflat> -t constant_functions --log out.log -o out.v ${_cli_functions} \
                   && grep -q 'assign w_static = 4;' out.v \
                   && grep -q \"assign w_body = 8'd49;\" out.v \
                   && grep -q 'assign w_cond = 9;' out.v \
                   && grep -q 'assign w_logical = 1;' out.v \
                   && grep -q 'assign w_state = acc(2);' out.v \
                   && grep -q 'assign w_deep = deep(0);' out.v \
                   && grep -q \"function 'deep' is called too deep\" out.log \
                   && test \"$(grep -c 'called too deep' out.log)\" -lt 20")
  set_tests_properties(test_cli_constant_functions PROPERTIES LABELS unittest)

  # Outputs are written in place: an existing file keeps its permissions and
  # its hard links, a read-only one is refused and kept, a symbolic link is
  # followed even when dangling. A stream is opened once and appended to: a
  # named pipe delivers the whole output to its reader; /dev/stdout, named or
  # reached through a link, appends to whatever it is redirected to, and
  # verilower writes no default state map beside it -- while a regular file
  # under /dev (/dev/shm) is a file like any other. Two outputs naming the
  # same file are refused, the file kept. A write failing part way
  # (/dev/full, Linux) discards the files of the run rather than leave them
  # incomplete, emptying one that other hard links share.
  set(_cli_fsm ${CMAKE_CURRENT_SOURCE_DIR}/test/verilower/rs232_tx/src/rs232_tx.sv)
  set(_cli_inplace ${CMAKE_CURRENT_BINARY_DIR}/cli_inplace)
  add_test(NAME test_cli_output_in_place
           COMMAND sh -c "chmod -R u+w ${_cli_inplace} 2> /dev/null; rm -rf ${_cli_inplace} \
                   && mkdir ${_cli_inplace} && cd ${_cli_inplace} \
                   && flat() { $<TARGET_FILE:veriflat> --sv -t plain --log /dev/null -o \"$@\" ${_cli_plain}; } \
                   && echo x > perm.v && chmod 640 perm.v && ln perm.v perm_link.v \
                   && flat perm.v && test \"$(ls -l perm.v | cut -c1-10)\" = -rw-r----- \
                   && grep -q 'module plain' perm_link.v \
                   && { test \"$(id -u)\" = 0 || { echo kept > ro.v && chmod 444 ro.v \
                        && ! flat ro.v 2> /dev/null && test \"$(cat ro.v)\" = kept; }; } \
                   && mkdir gen && ln -s gen/out.v dangling.v && flat dangling.v \
                   && test -L dangling.v && grep -q 'module plain' gen/out.v \
                   && echo first > appended.v && flat /dev/stdout >> appended.v \
                   && test \"$(head -1 appended.v)\" = first && grep -q 'module plain' appended.v \
                   && $<TARGET_FILE:verilower> --sv -t rs232_tx --log lower.log -o /dev/stdout \
                      ${_cli_fsm} > lower.v \
                   && grep -q 'module rs232_tx' lower.v && grep -q 'no state map' lower.log \
                   && ln -s /dev/stdout stdout_link.v && echo first > linked.v \
                   && flat stdout_link.v >> linked.v \
                   && test \"$(head -1 linked.v)\" = first && grep -q 'module plain' linked.v \
                   && mkfifo pipe.v && { cat pipe.v > piped.v & } && flat pipe.v && wait \
                   && grep -q 'module plain' piped.v \
                   && { test ! -w /dev/shm || { shm=/dev/shm/veriparse_cli_$$.v \
                        && flat $shm && flat $shm \
                        && test \"$(grep -c 'module plain' $shm)\" = 1 && rm -f $shm; }; } \
                   && echo old > same.v && ln -s same.v same_link.v \
                   && ! $<TARGET_FILE:verilower> --sv -t rs232_tx --log same.log -o same.v \
                        --state-map same_link.v ${_cli_fsm} \
                   && grep -q 'are the same file' same.log && test \"$(cat same.v)\" = old \
                   && { test ! -e /dev/full || { echo old > full.v \
                        && ! $<TARGET_FILE:verilower> --sv -t plain --log /dev/null -o full.v \
                             --state-map /dev/full ${_cli_plain} \
                        && test ! -e full.v \
                        && echo old > shared.v && ln shared.v shared_link.v \
                        && ! $<TARGET_FILE:verilower> --sv -t plain --log /dev/null -o shared.v \
                             --state-map /dev/full ${_cli_plain} \
                        && test ! -s shared_link.v \
                        && ! $<TARGET_FILE:veripp> --log /dev/null ${_cli_plain} > /dev/full; }; }")
  set_tests_properties(test_cli_output_in_place PROPERTIES LABELS unittest TIMEOUT 60)

  # A malformed command line -- an unknown option, a missing or an invalid
  # value -- exits 1 with the error and the usage, never an abort on the
  # uncaught exception (exit 134). Exit code 1 exactly.
  add_test(NAME test_cli_bad_option
           COMMAND sh -c "rejects() { \"$@\" > /dev/null 2>&1; test $? -eq 1; }; \
                   for tool in $<TARGET_FILE:verilower> $<TARGET_FILE:veriflat> \
                               $<TARGET_FILE:veriobf> $<TARGET_FILE:veridump> \
                               $<TARGET_FILE:veripp>; do \
                     rejects $tool --no-such-option ${_cli_plain} || exit 1; \
                     rejects $tool --log || exit 1; \
                   done; \
                   for tool in $<TARGET_FILE:verilower> $<TARGET_FILE:veriflat> \
                               $<TARGET_FILE:veriobf>; do \
                     rejects $tool --seed not-a-number ${_cli_plain} || exit 1; \
                   done; \
                   rejects $<TARGET_FILE:veriobf> -t plain ${_cli_plain} \
                   && rejects $<TARGET_FILE:veridump> -t plain ${_cli_plain}")
  set_tests_properties(test_cli_bad_option PROPERTIES LABELS unittest)

  # A lexer error -- here an invalid `timescale unit -- fails the parse even
  # though the parser still builds a tree: every tool exits 1, names the
  # failure in its log and writes no output, instead of transforming what
  # the lexer let through.
  set(_cli_lexer ${CMAKE_CURRENT_SOURCE_DIR}/test/cli/lexer_error.sv)
  set(_cli_lexer_dir ${CMAKE_CURRENT_BINARY_DIR}/cli_lexer)
  add_test(NAME test_cli_lexer_error
           COMMAND sh -c "rm -rf ${_cli_lexer_dir} && mkdir ${_cli_lexer_dir} && cd ${_cli_lexer_dir} \
                   && fails() { \"$@\" --log run.log -o out.v ${_cli_lexer} > /dev/null 2>&1; \
                        test $? -eq 1 && test ! -e out.v && grep -q 'lexer error' run.log; } \
                   && fails $<TARGET_FILE:verilower> --sv -t lexer_error \
                   && fails $<TARGET_FILE:veriflat> --sv -t lexer_error \
                   && fails $<TARGET_FILE:veriobf> --sv \
                   && fails $<TARGET_FILE:veridump> --sv")
  set_tests_properties(test_cli_lexer_error PROPERTIES LABELS unittest)

  # A preprocessor error -- here an `include file that does not exist --
  # fails the run like a lexer error: every tool, veripp included, exits 1
  # and writes no output, instead of transforming the design without the
  # missing text.
  set(_cli_missing ${CMAKE_CURRENT_SOURCE_DIR}/test/cli/missing_include.v)
  set(_cli_missing_dir ${CMAKE_CURRENT_BINARY_DIR}/cli_missing_include)
  add_test(NAME test_cli_missing_include
           COMMAND sh -c "rm -rf ${_cli_missing_dir} && mkdir ${_cli_missing_dir} \
                   && cd ${_cli_missing_dir} \
                   && fails() { \"$@\" --log run.log -o out.v ${_cli_missing} > /dev/null 2>&1; \
                        test $? -eq 1 && test ! -e out.v \
                        && grep -q 'cannot find include file' run.log; } \
                   && fails $<TARGET_FILE:verilower> -t missing_include \
                   && fails $<TARGET_FILE:veriflat> -t missing_include \
                   && fails $<TARGET_FILE:veriobf> \
                   && fails $<TARGET_FILE:veridump> \
                   && fails $<TARGET_FILE:veripp>")
  set_tests_properties(test_cli_missing_include PROPERTIES LABELS unittest)

  # A --log file that cannot be opened is an error too: the tool says so on
  # stderr and exits 1 before doing any work, instead of dropping every
  # record in silence and exiting 0. A writable one receives the log, under
  # its name taken literally -- '%' is no pattern.
  set(_cli_log ${CMAKE_CURRENT_BINARY_DIR}/cli_log)
  add_test(NAME test_cli_unwritable_log
           COMMAND sh -c "rm -rf ${_cli_log} && mkdir ${_cli_log} && cd ${_cli_log} \
                   && run() { tool=$1; shift; \
                        $tool \"$@\" --log no_such_dir/x.log -o bad.out ${_cli_plain} 2> err.txt; \
                        test $? -eq 1 && test ! -e bad.out && grep -q 'cannot write log file' err.txt \
                        && $tool \"$@\" --log good.log -o good.out ${_cli_plain} \
                        && grep -q 'Veriparse version' good.log && rm good.log; } \
                   && run $<TARGET_FILE:verilower> --sv -t plain \
                   && run $<TARGET_FILE:veriflat> --sv -t plain \
                   && run $<TARGET_FILE:veriobf> --sv \
                   && run $<TARGET_FILE:veridump> --sv \
                   && run $<TARGET_FILE:veripp> \
                   && $<TARGET_FILE:veriflat> --sv -t plain --log 'run%N.log' -o pct.v ${_cli_plain} \
                   && grep -q 'Veriparse version' 'run%N.log' && test ! -e run0.log")
  set_tests_properties(test_cli_unwritable_log PROPERTIES LABELS unittest)

endif()
