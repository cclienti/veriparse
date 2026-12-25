// Wait at least one edge, then until a condition: two cut points and one
// behaviour. Under --fsm-merge each pair of waits is one state, named after
// the first, and the process keeps one state per distinct thing it does
// (ADR-0014 §10.4).
module fsm_merge0(input logic clk, input logic rst_n, input logic beat, input logic [7:0] d,
                  output logic [7:0] a, output logic [7:0] b, output logic ready);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        a <= 8'd0;
        b <= 8'd0;
        ready = 1'b0;
        @(posedge clk);
        forever begin
            ready = 1'b1;
            begin : HEAD
                @(posedge clk);
            end
            while (!beat) begin : HEAD_HOLD
                ready = 1'b1;
                @(posedge clk);
            end
            a <= d;
            ready = 1'b0;
            @(posedge clk);
            b <= a;
            ready = 1'b0;
            @(posedge clk);
        end
    end
endmodule
