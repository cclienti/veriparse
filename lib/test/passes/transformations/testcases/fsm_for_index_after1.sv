module fsm_for_index_after1 (
    input logic clk,
    input logic rst_n,
    input logic [3:0] d,
    output logic [2:0] w,
    output logic done
);

    int i;

    task automatic scan(input int n);
        for (i = 0; i < n; i++) if (d[i]) break;
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        done <= 1'b0;
        forever begin
            @(posedge clk);
            scan(4);
            done <= 1'b1;
            @(posedge clk);
            done <= 1'b0;
        end
    end

    assign w = 3'(i);

endmodule
