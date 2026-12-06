// Immediate assertions through flattening (ADR-0023): an elaboration check
// on the parameters of an instance, and assertions on its signals.
module assert0_sub #(parameter int W = 8, parameter int AW = 11)
   (input logic clk, input logic [W-1:0] a, output logic [W-1:0] y);
   localparam int LIMIT = AW + 1;

   initial begin
      assert (W <= AW)
        else $fatal(1, "W must be <= AW");
      assume (LIMIT > W);
   end

   logic [W-1:0] acc;
   always_ff @(posedge clk) begin
      acc <= acc + a;
      assert (acc + a >= acc)
        else $error("overflow");
      cover (acc == '1);
   end

   always_comb begin
      y = acc;
      assert #0 (y == acc) $display("ok");
      else $error("mismatch");
   end
endmodule

module assert0 (input logic clk, input logic [3:0] a, output logic [3:0] y0, output logic [5:0] y1);
   assert0_sub #(.W(4), .AW(4)) u0 (.clk(clk), .a(a), .y(y0));
   assert0_sub #(.W(6)) u1 (.clk(clk), .a({2'b00, a}), .y(y1));
endmodule
