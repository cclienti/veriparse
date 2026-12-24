// An automatic task forwards its output to another task and waits, called
// from two processes: each call has its own register (ADR-0014 §7.4).
module fsm_task_output2 (
    input logic clk,
    input logic rst_n,
    input logic d,
    output logic a,
    output logic b
);

    task automatic helper(output logic y);
        y = d;
    endtask

    task automatic outer(output logic o);
        helper(o);
        @(posedge clk);
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        a <= 1'b0;
        forever begin
            @(posedge clk);
            outer(a);
        end
    end

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        b <= 1'b0;
        forever begin
            @(posedge clk);
            outer(b);
        end
    end

endmodule
