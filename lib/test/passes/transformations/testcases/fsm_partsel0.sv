// A field captured a byte at a time through part selects, with no reset
// value: the two selects together assign the register, so the read of the
// whole field after them needs none (ADR-0014 §6.4).
module fsm_partsel0(input logic clk, input logic rst_n, input logic [7:0] d,
                    output logic [15:0] f, output logic [15:0] q);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 16'd0;
        forever begin
            @(posedge clk); f[15:8] <= d;
            @(posedge clk); f[7:0] <= d;
            @(posedge clk); q <= f;
        end
    end
endmodule
