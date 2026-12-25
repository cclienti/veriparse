// A path read in a task into one of its own blocks: the lowering consumes the
// block, and the task that another process still calls is not what the
// machine runs.
module fsm_task_err30 (input logic clk, input logic rst_n, input logic [7:0] x,
                       output logic [7:0] q, output logic [7:0] w);
    logic [7:0] s;
    task t0(input logic [7:0] v, output logic [7:0] o);
        o = 0;
        for (int i = 0; i < 2; i++) begin : L
            begin : b
                logic [7:0] m;
                m = v + i;
            end
            o = o ^ b.m;
        end
    endtask
    always_comb t0(x ^ 8'h55, w);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        forever begin
            t0(x, s);
            q <= s;
            @(posedge clk);
        end
    end
endmodule
