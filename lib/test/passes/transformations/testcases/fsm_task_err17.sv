module fsm_task_err17 (input logic clk, input logic rst_n,
                  input logic [7:0] d, output logic [7:0] q,
                  output logic done);
    task automatic grab();
        begin
            logic [7:0] held;
            held <= d;
            @(posedge clk);
            q <= held;
            @(posedge clk);
        end
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0; done <= 1'b0;
        @(posedge clk);
        grab();
        grab();
        done <= 1'b1;
    end
endmodule
