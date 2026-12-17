// A path from the parent into a task: its argument and a local of a block in
// it were renamed, for the port and the block of those names.
module hier_subroutine0_leaf (input logic [7:0] v, output logic [7:0] y, output logic [7:0] z);
  always_comb begin : o
    begin : blk
      logic [7:0] t;
      t = v + 8'd1;
      z = t;
    end
  end
  task put(input logic [7:0] v);
    begin : blk
      logic [7:0] t;
      t = v + 8'd2;
      y = t;
    end
  endtask
  always_comb put(v ^ 8'd3);
endmodule

module hier_subroutine0 (input logic [7:0] x, output logic [7:0] y, output logic [7:0] z,
                         output logic [7:0] a, output logic [7:0] b);
  hier_subroutine0_leaf u (.v(x), .y(y), .z(z));
  assign a = u.put.v;
  assign b = u.put.blk.t;
endmodule
