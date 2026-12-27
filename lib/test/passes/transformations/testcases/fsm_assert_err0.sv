// Before the first wait, an assertion whose action commits a register is
// refused: the reset branch would run it at every cycle (ADR-0014 §5.1).
module fsm_assert_err0 (
    input logic clk,
    input logic rst_n,
    input logic c,
    output logic [7:0] q
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        assert (c)
        else q <= 8'd5;
        forever begin
            @(posedge clk);
            q <= q + 8'd1;
        end
    end

endmodule
