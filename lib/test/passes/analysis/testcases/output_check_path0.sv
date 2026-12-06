// A hierarchical name through a named block: the block must declare the
// name the path ends on. `blk.tmp` is declared, `blk.gone` is not.
module output_check_path0 (input logic clk, input logic [3:0] a, output logic [3:0] y,
                           output logic [3:0] p, output logic [3:0] q);
  always_ff @(posedge clk) begin : blk
    logic [3:0] tmp;
    tmp = a + 4'd1;
    y <= tmp;
  end
  assign p = blk.tmp;
  assign q = blk.gone;
endmodule
