// A static local takes its initial value once (IEEE 1800-2017 §6.21): the
// counter goes on from one call to the next, in an automatic task too.
module fsm_static_err0(input var logic clk, input logic rst_n,
    input logic [7:0] x, input logic [7:0] y,
    output logic [7:0] q, output logic [7:0] r);
    task automatic count;
        static logic [7:0] n = 8'd5;
        n = n + 8'd1;
        q <= n;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        @(posedge clk);
        forever begin
            count();
            @(posedge clk);
        end
    end
endmodule
