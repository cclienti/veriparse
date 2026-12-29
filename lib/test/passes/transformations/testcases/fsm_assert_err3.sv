// An assertion that is lowered as an if may not call a system function in
// its condition: the walk copies the condition of an if (ADR-0014 §6.5).
module fsm_assert_err3 (
    input logic clk,
    input logic rst_n,
    input logic [3:0] d,
    output logic [3:0] q,
    output logic err_q
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        err_q <= 1'b0;
        forever begin
            @(posedge clk);
            assert ($time < 64'd100) else err_q <= 1'b1;
            q <= d;
        end
    end

endmodule
