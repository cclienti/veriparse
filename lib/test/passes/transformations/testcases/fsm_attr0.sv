module fsm_attr0 (
    input logic clk,
    input logic rst_n,
    output logic q
);

    (* keep = "true", veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 1'b0;
        @(posedge clk);
        q <= 1'b1;
        @(posedge clk);
    end

endmodule
