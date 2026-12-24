// The arguments take the values of the segment, and a branch keeps the call
// on its own path (ADR-0014 §6.5).
module fsm_systask0 (
    input logic clk,
    input logic rst_n,
    input logic a,
    input logic [3:0] d,
    output logic [3:0] q,
    output logic [3:0] errors
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        errors <= '0;
        forever begin
            @(posedge clk);
            begin
                logic [3:0] t;
                t = d + 4'd1;
                $display("%0t %h %h", $time, t, q);
                assert (t != 4'd3) else begin
                    errors <= errors + 4'd1;
                    $error("t=%h", t);
                end
                q <= t;
            end
            if (d == 4'd9) $write("nine\n");
            if (a) begin
                $fatal(1, "stop");
                @(posedge clk);
            end
            assume (d != 4'd15);
            cover (a) $info("covered");
        end
    end

endmodule
