module fsm_for_index_err0 (
    input logic clk,
    input logic rst_n,
    input logic [3:0] d,
    output logic [2:0] w
);

    task automatic scan(input int n, output logic [2:0] pos);
        int j;
        for (j = 0; j < n; j++) if (d[j]) break;
        pos = 3'(j);
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        w <= '0;
        forever begin
            logic [2:0] p;
            @(posedge clk);
            scan(4, p);
            w <= p;
        end
    end

endmodule
