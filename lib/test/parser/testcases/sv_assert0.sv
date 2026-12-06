// Immediate assertions (IEEE 1800-2017 16.3, A.6.10): simple and deferred,
// with every shape of action block.
module sv_assert0 #(parameter int W = 8, parameter int AW = 11)
   (input logic clk, input logic [W-1:0] a, input logic [W-1:0] b, output logic [W-1:0] y);

   initial begin
      assert (W <= AW)
        else $fatal(1, "W must be <= AW");
      assert (W > 0);
      assert (W > 1) $display("wide");
      assert (W > 2) $display("wider");
      else $error("narrow");
      assert (W > 3) begin
         $display("pass");
      end
      else begin
         $error("fail");
      end
      assert (W > 4) else;
      assume (AW > 0) else $fatal(1, "AW");
      cover (W == 8);
      cover (W == 8) $display("covered");
   end

   always_comb begin
      y = a + b;
      assert #0 (y >= a) else $error("overflow");
      assert final (y >= b);
      assume #0 (a != b);
      cover final (a == b) $display("equal");
   end

   // An else binds to the closest assertion or if.
   always_ff @(posedge clk) begin
      if (a == 0)
        assert (b == 0)
          else $error("b");
      assert (a != b)
        if (a == 1) $display("one");
        else $display("other");
   end
endmodule
