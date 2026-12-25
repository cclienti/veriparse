module fsm_sysfunc_err1 (
    input logic clk,
    input logic rst_n,
    output logic [7:0] q
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        if ($random & 1) q <= 8'd1;
        @(posedge clk);
    end

endmodule
