module fsm_real_err4 (input var logic clk, input logic rst_n, input logic [7:0] a,
                     output logic [7:0] q, output logic [7:0] r, output logic [7:0] o);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        r <= '0;
        o = '0;
        @(posedge clk);
        r <= a;
        o = '0;
        @(posedge clk);
        o = '0;
        @(posedge clk);
        o = r + 2.5;
        q <= o + 1;
        @(posedge clk);
        o = '0;
    end
endmodule
