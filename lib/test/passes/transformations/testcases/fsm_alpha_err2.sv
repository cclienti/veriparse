module fsm_alpha_err2 (input var logic clk, input logic rst_n, input logic [7:0] x,
                       output logic [7:0] q);
    task automatic t(input logic [7:0] a);
        logic [7:0] a;
        a = 8'd1;
        q <= a;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        t(x);
    end
endmodule
