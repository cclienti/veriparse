module fsm_real_err2 (input var logic clk, input logic rst_n, input logic [7:0] a,
                     output logic [7:0] q);
    task half(inout real f);
        f <= f / 2;
    endtask
    real x;
    (* veriparse_fsm *)
    initial begin
        q <= '0; x <= 1;
        @(posedge clk);
        half(x);
    end
endmodule
