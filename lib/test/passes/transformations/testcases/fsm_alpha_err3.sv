module fsm_alpha_err3 (input var logic clk, input logic rst_n, input logic [7:0] x,
                       output logic [7:0] q);
    task automatic t(input logic [7:0] a);
        logic [7:0] b;
        logic [7:0] b;
        b = a;
        q <= b;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        t(x);
    end
endmodule
