// A path from the parent into a task of an instance.
module hier_subroutine0_leaf (input logic [7:0] v, output logic [7:0] y);
  task put(input logic [7:0] v);
    y = v + 8'd2;
  endtask
  always_comb put(v ^ 8'd3);
endmodule

module hier_subroutine0 (input logic [7:0] x, output logic [7:0] y, output logic [7:0] a);
  hier_subroutine0_leaf u (.v(x), .y(y));
  assign a = u.put.v;
endmodule
