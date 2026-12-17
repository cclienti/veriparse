// A block local and the argument of a function named as a signal of their
// module are renamed when the module is resolved: the paths written in the
// parent follow them, and the signal keeps its name (IEEE 1800-2017 §23.6).
module hier_renamed_local0_sub (input logic [7:0] a, output logic [7:0] b, output logic [7:0] c);
  logic [7:0] t, w;
  assign t = a ^ 8'h11;
  assign w = t;
  always_comb begin : blk
    logic [7:0] t;
    t = a + 8'd1;
    b = t ^ w;
  end
  if (1) begin : g
    logic [7:0] w;
    assign w = a + 8'd2;
    assign c = w;
  end
endmodule

module hier_renamed_local0 (input logic [7:0] x, output logic [7:0] y);
  logic [7:0] b, c;
  hier_renamed_local0_sub u (.a(x), .b(b), .c(c));
  assign y = u.blk.t ^ u.t ^ u.g.w ^ u.w ^ b ^ c;
endmodule
