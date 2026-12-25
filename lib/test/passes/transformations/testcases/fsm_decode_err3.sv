module fsm_decode_err3 (input logic clk, input logic rst_n, output logic busy);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        busy = 1'b0;
        @(posedge clk);
        busy = 1'b1;
        (* veriparse_no_unroll *)
        repeat (4) @(posedge clk);
        busy = 1'b0;
        @(posedge clk);
    end
endmodule
