// An assignment pattern assigned to a decoded output and read later in
// the segment: the pattern takes its shape from the output (IEEE 1800-2017
// §10.9), so the readers take a wire of the output's type, never the
// pattern under a cast (ADR-0014 §6.1, §6.2).
module fsm_decode_read1(input logic clk, input logic rst_n, input logic [3:0] a,
                        output logic [1:0][3:0] m, output logic [1:0][3:0] mm,
                        output logic [15:0] q);
    logic [3:0] k;
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        m = '{4'd0, 4'd0};
        mm <= 8'd0;
        q <= 16'd0;
        k <= 4'd9;
        @(posedge clk);
        forever begin
            m = '{k, 4'd1};
            mm <= m;
            q <= {m, m[1], m[0]};
            @(posedge clk);
            m = '{4'd2, 4'd3};
            k <= a;
            @(posedge clk);
        end
    end
endmodule
