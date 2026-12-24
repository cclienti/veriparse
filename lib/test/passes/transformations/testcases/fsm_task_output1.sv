// A static task that commits its argument, called from two processes: each
// process has its own register for the argument (ADR-0014 §7.4).
module fsm_task_output1 (
    input logic clk,
    input logic rst,
    input logic [3:0] d,
    output logic [3:0] q,
    output logic [3:0] r
);

    task put(output logic [3:0] o);
        o <= d;
    endtask

    (* veriparse_fsm, veriparse_reset = "rst" *)
    initial begin
        q <= '0;
        forever begin
            @(posedge clk);
            put(q);
        end
    end

    (* veriparse_fsm, veriparse_reset = "rst" *)
    initial begin
        r <= '0;
        forever begin
            @(posedge clk);
            put(r);
        end
    end

endmodule
