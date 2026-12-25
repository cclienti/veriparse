module fsm_types_err0 (input var logic clk, input logic rst_n, input logic [7:0] x,
                       output logic [7:0] q);
    task t(input logic [7:0] a);
        logic [$high(a):0] b;
        b <= a;
        @(posedge clk);
        q <= b;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        t(x);
    end
endmodule
