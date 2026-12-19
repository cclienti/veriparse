module fsm_real_err5 (input var logic clk, input logic rst_n, output logic [7:0] q);
    task half(output real f);
        f <= 1.5;
        @(posedge clk);
    endtask
    real x;
    (* veriparse_fsm *)
    initial forever begin
        @(posedge clk);
        half(x);
        q <= int'(x);
    end
endmodule
