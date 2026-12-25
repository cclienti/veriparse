// A task actual takes its formal's width and sign at the call (ADR-0014
// §7.4, IEEE 1800-2017 §13.5). One that folds once the loop is unrolled is a
// constant like a literal: it substitutes, and the formal read on every lap
// of the waiting loop needs no register. A signal of another type is cast.
module fsm_task_arg0(input logic clk, input logic rst_n, input logic v,
                     input logic [3:0] n,
                     output logic flag, output logic [15:0] r);
    task automatic take(input logic f, input logic [7:0] d);
        forever begin
            flag <= f;
            r <= {d, d};
            @(posedge clk);
            if (v) break;
        end
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        flag <= 1'b0;
        r <= '0;
        @(posedge clk);
        forever begin
            for (int i = 0; i < 2; i++) take(i == 0, i + 255);
            take(1'b1, 4'd3);
            take(v, n);
        end
    end
endmodule
