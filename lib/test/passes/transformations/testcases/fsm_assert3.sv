// An assertion whose action commits a register is an if: the commit does
// not depend on what the synthesizer does with an assertion (ADR-0014 §6.5).
module fsm_assert3 (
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
            assert (d != 4'd3) else err_q <= 1'b1;
            q <= d;
        end
    end

endmodule
