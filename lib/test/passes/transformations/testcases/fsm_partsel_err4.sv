// A concatenation names no single register to commit (ADR-0014 §6.4,
// §9).
module fsm_partsel_err4(input logic clk, input logic rst_n, input logic c,
                        input logic [7:0] d, input logic [3:0] i,
                        output logic [15:0] q);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 16'd0;
        forever begin
            @(posedge clk);
            {q[15:8], q[7:0]} <= {d, d};
        end
    end
endmodule
