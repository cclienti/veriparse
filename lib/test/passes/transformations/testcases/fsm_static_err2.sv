// Two processes wait in one static task: the argument of one call replaces
// that of the other (IEEE 1800-2017 §13.3.1).
module fsm_static_err2(input var logic clk, input logic rst_n,
    input logic [7:0] x, input logic [7:0] y,
    output logic [7:0] q, output logic [7:0] r);
    task until_x(input logic [7:0] v);
        @(posedge clk);
        while (x != v) @(posedge clk);
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        @(posedge clk);
        forever begin
            until_x(y); q <= q + 8'd1;
            @(posedge clk);
        end
    end
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        r <= 8'd0;
        @(posedge clk);
        forever begin
            until_x(8'd3); r <= r + 8'd1;
            @(posedge clk);
        end
    end
endmodule
