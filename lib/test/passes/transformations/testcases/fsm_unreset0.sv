// Registers read as data with no reset value: a shift register, an
// argument a function ignores, a flag that guards a plain write. They stay
// out of the reset branch (ADR-0014 §6).
module fsm_unreset0 (
    input logic clk,
    input logic rst_n,
    input logic v,
    input logic d,
    output logic [3:0] sh,
    output logic [3:0] q,
    output logic [3:0] n
);
    logic [3:0] unused;
    logic       f;

    function automatic logic [3:0] first(input logic [3:0] a, input logic [3:0] b);
        first = a;
    endfunction

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        n <= 4'd0;
        forever begin
            @(posedge clk);
            sh <= {sh[2:0], d};
            if (f) q <= sh;
            else   q <= first(n, unused);
            while (!v) @(posedge clk);
            n <= n + 4'd1;
            f <= d;
            unused <= n;
        end
    end
endmodule
