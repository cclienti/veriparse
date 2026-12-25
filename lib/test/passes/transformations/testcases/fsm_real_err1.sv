module fsm_real_err1 (input var logic clk, input logic rst_n, input logic [7:0] a,
                     output logic [7:0] q);
    task automatic half(input real f);
        q <= f / 2;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        half(a);
    end
endmodule
