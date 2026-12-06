// An immediate assertion as the whole body of a function and of a task
// (IEEE 1800-2017 A.2.6, A.2.7, A.6.10).
module sv_assert_subroutine0 (input logic [3:0] a, output logic [3:0] y);
  function automatic logic [3:0] f(input logic [3:0] x);
    assert (x != 0) else $error("zero");
  endfunction
  task automatic tk(input logic [3:0] x);
    assert (x != 0);
  endtask
  task automatic tc(input logic [3:0] x);
    cover #0 (x == 4'd3);
  endtask
  assign y = f(a);
endmodule
