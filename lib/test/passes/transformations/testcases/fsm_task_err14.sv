module fsm_task_err14 (input var logic clk, input var logic clk2, input logic rst_n,
                       output logic [7:0] q);
    task automatic tick(const ref logic ck);
        begin
            q <= q + 8'd1;
            @(posedge ck);
        end
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        tick(clk);
        tick(clk2);
    end
endmodule
