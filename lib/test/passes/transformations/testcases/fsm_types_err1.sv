module fsm_types_err1 (input var logic clk, input logic rst_n, input logic [7:0] x,
                       output logic [7:0] q);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        begin
            logic [7:0] a;
            logic [a:0] b;
            a = x;
            b = a;
            q <= b;
        end
    end
endmodule
