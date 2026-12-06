// The null statement (IEEE 1800-2017 A.6.4 statement_or_null): under a case
// item, a loop, a conditional and an event control, and alone in a block, a
// function and a task.
module sv_null_stmt0 (input logic clk, input logic [1:0] s, input logic a, output logic y);
  function automatic logic f(input logic v);
    ;
    f = v;
  endfunction
  task automatic t(input logic v);
    ;
    begin
      y <= v;
    end
  endtask
  always @(posedge clk) begin
    ;
    case (s)
      2'd0: ;
      2'd1: y <= f(a);
      default: ;
    endcase
    for (int i = 0; i < 2; i++) ;
    while (0) ;
    repeat (2) ;
    if (a) ; else ;
    @(posedge clk) ;
  end
endmodule
