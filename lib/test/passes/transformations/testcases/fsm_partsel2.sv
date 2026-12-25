// A register assigned whole on one path and by selects that cover it on
// another is assigned where the paths meet, across states and across the
// arms of a branch inside one state (ADR-0014 §6.4).
module fsm_partsel2(input logic clk, input logic rst_n, input logic c,
                    input logic [7:0] d,
                    output logic [15:0] o, output logic [15:0] p);
    logic [15:0] f, g;
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        o <= 16'd0;
        p <= 16'd0;
        forever begin
            @(posedge clk);
            if (c) begin
                f <= {d, d};
                @(posedge clk);
            end else begin
                f[15:8] <= d;
                f[7:0] <= ~d;
                @(posedge clk);
                o <= 16'd3;
                @(posedge clk);
            end
            if (c) g <= {d, d};
            else begin
                g[15:8] <= d;
                g[7:0] <= d;
            end
            @(posedge clk);
            o <= f;
            p <= g;
        end
    end
endmodule
