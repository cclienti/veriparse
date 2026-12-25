module fsm_real0 (input var logic clk, input logic rst_n, input logic c,
                  output logic [7:0] q, output logic [7:0] r);
    task automatic above(input real f);
        real g;
        g = f / 2;
        if (g > 0.4) q <= 8'd1; else q <= 8'd2;
    endtask
    task automatic written(input real f);
        f = f / 2;
        r <= f * 4;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0; r <= '0;
        @(posedge clk);
        begin
            real t;
            t = 1;
            if (t / 2 == 0.5) q <= 8'd3; else q <= 8'd4;
            t = 3;
            r <= t / 2 * 4;
        end
        @(posedge clk);
        above(1);
        written(5);
        @(posedge clk);
        if (c) begin
            real t;
            t = 7;
            r <= t / 2 * 2;
        end
    end
endmodule
