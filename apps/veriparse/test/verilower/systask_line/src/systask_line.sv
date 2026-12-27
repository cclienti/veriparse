// System tasks before the first wait and in the states, the time in an
// assigned value, and assertions whose action waits, calls a task or jumps.
module systask_line (
    input  logic        clk,
    input  logic        rst_n,
    input  logic        c,
    input  logic [7:0]  d,
    output logic [7:0]  q,
    output logic [7:0]  n,
    output logic [7:0]  laps,
    output logic [63:0] stamp
);
    task automatic hold(input logic [7:0] x);
        n <= n ^ x;
        @(posedge clk);
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        $display("PRINT start");
        assert (c == 1'b0) else $fatal(1, "c at reset");
        q     <= 8'd42;
        n     <= 8'd0;
        laps  <= 8'd0;
        stamp <= 64'd0;
        forever begin
            @(posedge clk);
            stamp <= $time;
            q <= d + 8'd7;
            if (d == 8'd200) $display("PRINT d=%0d at %0t", d, $time);
            // A wait, a task and a '<=' in an action.
            assert (d[2:0] != 3'd3) else begin
                n <= n + 8'd1;
                @(posedge clk);
                hold(d);
            end
            if (c) begin
                q <= d;
                @(posedge clk);
            end
            // A jump in an action, in a loop the machine keeps.
            while (d[3]) begin
                laps <= laps + 8'd1;
                @(posedge clk);
                assert (!d[4]) else break;
            end
        end
    end
endmodule
