module fsm_real1 (input var logic clk, input logic rst_n,
                  output logic [7:0] q, output logic [7:0] r);
    task automatic waits(input int n);
        repeat (n) @(posedge clk);
        q <= 8'd9;
    endtask
    task automatic bits(input logic [3:0] k);
        r <= {4'd0, k};
    endtask
    task automatic outer(input real f);
        waits(f);
        bits(f);
        @(posedge clk);
        begin
            logic [3:0] t;
            t = f / 2;
            r <= {4'd1, t};
        end
        if (!f) q <= 8'd1; else q <= 8'd2;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0; r <= '0;
        @(posedge clk);
        outer(3);
    end
endmodule
