module fsm_prune_err0 (
    input logic clk,
    input logic rst_n,
    output logic [7:0] q
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        if ($random & 1) begin
            q <= 8'd1;
            @(posedge clk);
        end
        q <= 8'd2;
        @(posedge clk);
    end

endmodule
