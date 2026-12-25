// A task whose statements, clock waits included, stand directly in its
// body (IEEE 1800-2017 A.2.7).
module fsm_task_bare0 (input logic clk, input logic rst_n, input logic abort,
                       output logic [7:0] q, output logic done);
    task grab();
        q <= 8'd1;
        @(posedge clk);
        if (abort) return;
        q <= 8'd2;
        @(posedge clk);
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0; done <= 1'b0;
        @(posedge clk);
        grab();
        done <= 1'b1;
        @(posedge clk);
    end
endmodule
