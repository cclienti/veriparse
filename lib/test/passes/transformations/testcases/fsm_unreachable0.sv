// The waits after a forever that nothing breaks out of are cut points no
// path reaches: they give no state, so three states are left and the state
// register has two bits. The decoded output has no arm for them either.
module fsm_unreachable0(input logic clk, input logic rst_n,
                        output logic [1:0] q, output logic busy);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 2'd0;
        busy = 1'b0;
        @(posedge clk);
        forever begin
            q <= 2'd1;
            busy = 1'b1;
            @(posedge clk);
            q <= 2'd2;
            busy = 1'b0;
            @(posedge clk);
        end
        q <= 2'd3;
        busy = 1'b1;
        @(posedge clk);
        q <= 2'd0;
        busy = 1'b0;
        @(posedge clk);
    end
endmodule
