module fsm_real_err0 (input var logic clk, input logic rst_n, input logic [7:0] a,
                     output logic [7:0] q);
    (* veriparse_fsm *)
    initial begin
        q <= '0;
        @(posedge clk);
        begin real t; t = a; q <= t / 2; end
    end
endmodule
