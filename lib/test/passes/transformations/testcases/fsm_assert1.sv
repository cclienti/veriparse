// The action of an assertion is lowered as that of an if: a jump, a task, a
// '=' to a decoded output (ADR-0014 §6.5).
module fsm_assert1 (
    input logic clk,
    input logic rst_n,
    input logic [3:0] d,
    output logic [3:0] q,
    output logic busy
);

    task automatic load(input logic [3:0] x);
        q <= x;
        @(posedge clk);
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        busy = 1'b0;
        forever begin
            @(posedge clk);
            busy = 1'b1;
            assume (d != 4'd4) load(d);
            assert (d != 4'd3) busy = 1'b1; else busy = 1'b1;
            @(posedge clk);
            busy = 1'b1;
            while (d[0]) begin
                @(posedge clk);
                busy = 1'b1;
                assert (d != 4'd5) else break;
            end
            cover (d == 4'd6) begin
                q <= 4'd6;
                @(posedge clk);
            end
            busy = 1'b0;
        end
    end

endmodule
