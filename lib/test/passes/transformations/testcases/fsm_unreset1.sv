module fsm_unreset1 (input logic clk, input logic rst_n, output logic [7:0] acc);

   (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
   initial begin
      @(posedge clk);
      if (acc == 8'd0)
        @(posedge clk);
      @(posedge clk);
      acc <= 8'd0;
   end
endmodule
