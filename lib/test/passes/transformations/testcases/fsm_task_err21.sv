module fsm_task_err21 (input logic clk, input logic rst_n, input logic [7:0] d,
                       output logic [7:0] q, output logic [7:0] p);
    task put(input logic [7:0] data);
        begin
            q <= data;
            @(posedge clk);
        end
    endtask
    assign p = put.data;
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        forever put(d);
    end
endmodule
