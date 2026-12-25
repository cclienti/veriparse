// A decoded output read later in the segment that assigns it is read as
// the output holds the value, at its declared width and sign: the sum keeps
// its carry in the 8-bit output, and a 4-bit literal reads as 8 bits. The
// comb takes the values as written (ADR-0014 §6.1, §6.2).
module fsm_decode_read0(input logic clk, input logic rst_n,
                        output logic [7:0] y, output logic signed [7:0] z,
                        output logic [15:0] q, output logic [15:0] r,
                        output logic [15:0] w);
    logic [3:0] k;
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        y = 8'd0;
        z = 8'sd0;
        q <= 16'd0;
        r <= 16'd0;
        w <= 16'd0;
        k <= 4'd9;
        @(posedge clk);
        forever begin
            y = k + k;
            z = k;
            q <= {y, y};
            w <= 16'(z);
            @(posedge clk);
            y = 4'd3;
            z = -8'sd2;
            r <= {y, y};
            w <= 16'(z);
            @(posedge clk);
        end
    end
endmodule
