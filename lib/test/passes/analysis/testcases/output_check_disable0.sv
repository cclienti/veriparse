// A disable statement of a named block inside the block of a process.
module output_check_disable0 (input logic clk, input logic [7:0] x, output logic [7:0] a);
  always_ff @(posedge clk) begin : p
    begin : blk
      logic [7:0] t;
      t = x + 8'd1;
      if (x[0]) disable blk;
      a <= t;
    end
  end
endmodule
