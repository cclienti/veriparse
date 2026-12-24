// Three drivers, each on its own bits of one register.
module fsm_multidrive2 (
    input logic clk,
    input logic rst_n,
    input logic [3:0] d,
    output logic [11:0] q
);

    assign q[11:8] = d;

    always_ff @(posedge clk) q[7:4] <= d;

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q[3:0] <= '0;
        @(posedge clk);
        q[3:0] <= d;
        @(posedge clk);
    end

endmodule
