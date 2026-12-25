// A chip enable that reads one bit of a register: the init segment gives
// that bit its value through a select, and the enable asks for no other
// (ADR-0014 §5.3, §6.4).
module fsm_partsel3(input logic clk, input logic rst_n, input logic [7:0] d,
                    output logic [15:0] o);
    logic [15:0] f;
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        o <= 16'd0;
        f[0] <= 1'b1;
        forever begin
            @(posedge clk iff f[0]);
            o <= o + 16'd1;
            @(posedge clk iff f[0]);
            f[0] <= d[0];
        end
    end
endmodule
