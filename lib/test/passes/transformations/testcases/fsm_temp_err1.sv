module fsm_temp_err1 (
    input logic clk,
    input logic rst_n,
    input logic [7:0] a,
    output logic [7:0] q
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        begin
            logic [7:0] t;
            t = a;
            @(posedge clk);
            q <= t;
        end
        @(posedge clk);
    end

endmodule
