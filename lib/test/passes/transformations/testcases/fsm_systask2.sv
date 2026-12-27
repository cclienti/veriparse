// Before the first wait, a system task and an assertion are copied into the
// reset branch, with the reset values (ADR-0014 §5.1).
module fsm_systask2 (
    input logic clk,
    input logic rst_n,
    input logic [3:0] d,
    output logic [3:0] q,
    output logic [63:0] start
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        $display("start");
        assert (d != 4'd3);
        q <= '0;
        start <= $time;
        forever begin
            @(posedge clk);
            q <= d;
            start <= $time;
        end
    end

endmodule
