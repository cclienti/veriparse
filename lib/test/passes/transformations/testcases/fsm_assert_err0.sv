module fsm_assert_err0 (
    input logic clk,
    input logic rst_n,
    input logic [3:0] d,
    output logic [3:0] q
);

    logic [3:0] mem [4];

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        assert (d != 4'd3) else @(posedge clk);
        q <= mem[d[1:0]];
        @(posedge clk);
    end

endmodule
