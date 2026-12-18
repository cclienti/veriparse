// A path from the parent into the block of a process of an instance.
module hier_process_block0_leaf (input logic [7:0] v, output logic [7:0] y);
  always_comb begin : blk
    logic [7:0] t;
    t = v + 8'd1;
    y = t;
  end
endmodule

module hier_process_block0 (input logic [7:0] x, output logic [7:0] y, output logic [7:0] a);
  hier_process_block0_leaf u (.v(x), .y(y));
  assign a = u.blk.t;
endmodule
