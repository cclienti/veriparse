// The same variable in a block of the process itself.
module fsm_static_err1(input var logic clk, input logic rst_n,
    input logic [7:0] x, input logic [7:0] y,
    output logic [7:0] q, output logic [7:0] r);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        @(posedge clk);
        forever begin
            begin
                static logic [7:0] n = 8'd5;
                n = n + 8'd1;
                q <= n;
            end
            @(posedge clk);
        end
    end
endmodule
