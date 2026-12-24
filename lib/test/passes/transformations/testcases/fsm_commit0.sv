// Two commits to one register in one cycle: on a straight path, past a
// branch, and through selects (ADR-0014 §6, §6.4).
module fsm_commit0 (input logic clk, input logic rst_n, input logic c,
                    input logic [7:0] d, input logic [3:0] i,
                    output logic [7:0] acc, output logic [15:0] q);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        acc <= 8'd0;
        q   <= 16'd0;
        forever begin
            @(posedge clk);
            acc <= d;
            if (c) acc <= d + 8'd1;
            acc[0] <= 1'b1;
            q    <= {d, d};
            q[i] <= c;
            q[0] <= d[0];
        end
    end
endmodule
