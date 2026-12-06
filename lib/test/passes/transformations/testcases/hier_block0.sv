// Hierarchical names into block scopes (ADR-0025): a named block and a
// generate block, from the module that holds them and through an instance,
// a nested generate block, and a block of a nested instance.
module hier_block0_leaf (input logic clk, input logic [3:0] a, output logic [3:0] y);
  always_ff @(posedge clk) begin : blk
    logic [3:0] tmp;
    tmp = a + 4'd1;
    y <= tmp;
  end
endmodule

module hier_block0_sub (input logic clk, input logic [3:0] a, output logic [3:0] y,
                        output logic [3:0] z);
  always_ff @(posedge clk) begin : blk
    logic [3:0] tmp;
    tmp = a + 4'd1;
    y <= tmp;
  end
  if (1) begin : g
    logic [3:0] w;
    assign w = a ^ 4'd3;
    if (1) begin : inner
      logic [3:0] v;
      assign v = w + 4'd1;
    end
  end
  logic [3:0] ly;
  hier_block0_leaf leaf (.clk(clk), .a(a), .y(ly));
  assign z = g.w ^ g.inner.v ^ ly;
endmodule

module hier_block0 (input logic clk, input logic [3:0] a, output logic [3:0] y,
                    output logic [3:0] z, output logic [3:0] p, output logic [3:0] q,
                    output logic [3:0] r, output logic [3:0] s, output logic [3:0] t,
                    output logic [3:0] v);
  logic [3:0] ly;
  always_ff @(posedge clk) begin : blk
    logic [3:0] tmp;
    tmp = a + 4'd2;
    ly <= tmp;
  end
  if (1) begin : g
    logic [3:0] w;
    assign w = a ^ 4'd5;
  end
  hier_block0_sub u (.clk(clk), .a(a), .y(y), .z(z));
  assign p = blk.tmp;
  assign q = g.w;
  assign r = u.blk.tmp;
  assign s = u.g.w;
  assign t = u.g.inner.v;
  assign v = u.leaf.blk.tmp ^ ly;
endmodule
