// A path from the parent into a block declared in a generate block without a
// name of an instance: nothing outside that block names it (IEEE 1800-2017
// 27.6).
module hier_unnamed_generate0_leaf (input logic [7:0] v, output logic [7:0] y);
  if (1) begin
    always_comb begin : blk
      logic [7:0] t;
      t = v + 8'd1;
      y = t;
    end
  end
endmodule

module hier_unnamed_generate0 (input logic [7:0] x, output logic [7:0] y, output logic [7:0] a);
  hier_unnamed_generate0_leaf u (.v(x), .y(y));
  assign a = u.blk.t;
endmodule
