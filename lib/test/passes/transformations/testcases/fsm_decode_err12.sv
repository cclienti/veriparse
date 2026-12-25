module fsm_decode_err12 (input logic clk, input logic rst_n, input logic mode,
                         output logic sel);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        if (mode) sel = 1'b1;
        else      sel = 1'b0;
        @(posedge clk);
        sel = 1'b0;
        @(posedge clk);
        sel = 1'b0;
    end
endmodule
