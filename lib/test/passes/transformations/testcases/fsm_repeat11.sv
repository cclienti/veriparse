module fsm_repeat11 (
    input logic clk,
    input logic rst_n,
    output logic [1:0] phase
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        phase <= 2'd0;
        @(posedge clk);
        (* veriparse_no_unroll *)
        repeat (3) @(posedge clk);
        phase <= 2'd1;
        (* veriparse_no_unroll *)
        repeat (9) @(posedge clk);
        phase <= 2'd2;
        @(posedge clk);
    end

endmodule
