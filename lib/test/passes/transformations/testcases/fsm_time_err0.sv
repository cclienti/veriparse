// Before the first wait, the value of a '<=' may not read the time: the
// reset branch would read it at every clock edge of the reset, where the
// source reads it once (ADR-0014 §5.1).
module fsm_time_err0 (
    input logic clk,
    input logic rst_n,
    output logic [63:0] t0,
    output logic [7:0] q
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        t0 <= $time;
        forever begin
            @(posedge clk);
            q <= q + 8'd1;
        end
    end

endmodule
