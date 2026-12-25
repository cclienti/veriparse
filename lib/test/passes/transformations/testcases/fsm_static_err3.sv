// The wait is in a task that the shared one calls, and the other caller is
// not lowered.
module fsm_static_err3(input var logic clk, input logic rst_n,
    input logic [7:0] x, input logic [7:0] y,
    output logic [7:0] q, output logic [7:0] r);
    task tick;
        @(posedge clk);
    endtask
    task late(input logic [7:0] v);
        tick();
        if (v != x) tick();
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        @(posedge clk);
        forever begin
            late(y); q <= q + 8'd1;
            @(posedge clk);
        end
    end
    initial late(8'd3);
endmodule
