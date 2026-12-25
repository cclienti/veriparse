module fsm_real_err3 (input var logic clk, input logic rst_n, input logic [7:0] a,
                     output logic [7:0] q);
    function automatic real scaled(input logic [7:0] x);
        return x * 1.5;
    endfunction
    task automatic put(input logic [7:0] v);
        q <= v;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        put(scaled(a));
    end
endmodule
