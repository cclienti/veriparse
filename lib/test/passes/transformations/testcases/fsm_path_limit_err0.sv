module fsm_path_limit_err0 (
    input logic clk,
    input logic rst_n,
    input logic [15:0] d,
    input logic [15:0] e,
    input logic [15:0] f,
    output logic [11:0] pos
);

    int i, j, k;

    task automatic scan();
        @(posedge clk);
        for (i = 0; i < 16; i++) if (d[i]) break;
        for (j = 0; j < 16; j++) if (e[j]) break;
        for (k = 0; k < 16; k++) if (f[k]) break;
        pos <= {4'(i), 4'(j), 4'(k)};
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        pos <= '0;
        forever scan();
    end

endmodule
