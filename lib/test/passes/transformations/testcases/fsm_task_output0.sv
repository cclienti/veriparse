// The copy-out of a static task reads the argument the previous call left:
// one storage for the two calls, so one register (ADR-0014 §7.4).
module fsm_task_output0 (input logic clk, input logic rst_n, input logic [3:0] d,
                         output logic [3:0] q, output logic [3:0] r);
    task get(output logic [3:0] o);
        @(posedge clk);
        o <= d;
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        forever begin
            get(q);
            get(r);
        end
    end
endmodule
