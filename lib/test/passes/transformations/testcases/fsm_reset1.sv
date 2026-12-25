module fsm_reset1 (
    input logic clk,
    input logic rst_n,
    output logic q
);

    logic clear;
    always_ff @(posedge clk) clear <= rst_n;

    (* veriparse_fsm, veriparse_reset = clear, veriparse_reset_level = 0 *)
    initial begin
        q <= 1'b0;
        @(posedge clk);
        q <= 1'b1;
        @(posedge clk);
    end

endmodule
