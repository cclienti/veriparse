module fsm_real2 (input var logic clk, input logic rst_n, output logic [7:0] q);
    function automatic real scaled(input int n);
        return n * 1.5;
    endfunction
    task automatic put(input real f);
        q <= f;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        put(scaled(3));
        @(posedge clk);
        begin
            real t;
            t = scaled(5);
            q <= t;
        end
    end
endmodule
