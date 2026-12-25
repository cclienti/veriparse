// States that resemble each other and are not equivalent: each pair differs
// in one thing, so --fsm-merge keeps every state (ADR-0014 §10.4).
module fsm_merge1(input logic clk, input logic rst_n, input logic v, input logic w,
                  output logic [3:0] q, output logic y);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 4'd0;
        y = 1'b0;
        begin : ENTRY
            @(posedge clk);
        end
        forever begin
            // OUT0 and OUT1 do the same and show another y.
            y = 1'b0;
            begin : OUT0
                @(posedge clk);
            end
            while (!v) begin : OUT1
                y = 1'b1;
                @(posedge clk);
            end
            // ACT0 and ACT1 both go to CHAIN0, with another commit.
            y = 1'b0;
            if (w) begin
                begin : ACT0
                    @(posedge clk);
                end
                q <= 4'd1;
            end else begin
                begin : ACT1
                    @(posedge clk);
                end
                q <= 4'd2;
            end
            // THEN and ELSE commit the same, on opposite values of v.
            y = 1'b0;
            if (w) begin
                begin : THEN
                    @(posedge clk);
                end
                if (v) q <= 4'd4;
            end else begin
                begin : ELSE
                    @(posedge clk);
                end
                if (v) ; else q <= 4'd4;
            end
            // CHAIN0 and CHAIN1 do nothing, and end up elsewhere: only
            // where they lead tells them apart.
            y = 1'b0;
            begin : CHAIN0
                @(posedge clk);
            end
            y = 1'b0;
            begin : CHAIN1
                @(posedge clk);
            end
            y = 1'b0;
            begin : GUARD0
                @(posedge clk);
            end
            while (!w) begin : GUARD1
                y = 1'b0;
                @(posedge clk);
                q <= 4'd3;
            end
        end
    end
endmodule
