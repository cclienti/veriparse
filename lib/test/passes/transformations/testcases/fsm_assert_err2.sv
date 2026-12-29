// In a task that an unmarked process calls too, the assertion stays one: an
// action that commits a register is refused there (ADR-0014 §6.5).
module fsm_assert_err2 (
    input logic clk,
    input logic rst_n,
    input logic [3:0] d,
    output logic [3:0] q,
    output logic err_q
);

    task automatic chk(input logic [3:0] x);
        assert (x != 4'd3) else err_q <= 1'b1;
    endtask

    always @(posedge clk) chk(d);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        forever begin
            @(posedge clk);
            chk(d);
            q <= d;
        end
    end

endmodule
