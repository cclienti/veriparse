module fsm_reset_err2 (
    input logic clk,
    input logic rst_n,
    output logic q
);

    localparam logic none = 1'b0;

    (* veriparse_fsm, veriparse_reset = "none" *)
    initial begin
        q <= 1'b0;
        @(posedge clk);
        q <= 1'b1;
        @(posedge clk);
    end

endmodule
