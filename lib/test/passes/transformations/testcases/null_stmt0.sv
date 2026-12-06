// The null statement (IEEE 1800-2017 A.6.4 statement_or_null) and the empty
// block, in every position that takes a statement: both flatten to a module
// whose text still holds a statement where the syntax requires one.
module null_stmt0 (input logic clk, input logic [1:0] s, input logic a, output logic y);
  function automatic logic f(input logic v);
    for (int i = 0; i < 2; i++) ;
    case (v) 1'b0: ; default: f = v; endcase
    ;
    f = v;
  endfunction
  task automatic t(input logic v);
    begin ; repeat (2) ; y <= v; end
  endtask
  generate
    for (genvar g = 0; g < 2; g++) begin : gg
      always @(posedge clk) begin for (int k = 0; k < 2; k++) begin end end
    end
  endgenerate
  always @(posedge clk) begin
    ;
    for (int i = 0; i < 2; i++) ;
    repeat (2) ;
    while (0) ;
    case (s) 2'd0: ; 2'd1: begin end 2'd2: if (a) ; default: t(f(a)); endcase
    if (a) begin end else begin end
  end
  always_comb begin end
endmodule
