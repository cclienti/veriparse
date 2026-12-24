module fsm_func1 (
    input logic clk,
    input logic rst_n,
    input logic [7:0] d,
    output logic [7:0] q
);

    function logic [7:0] twice(input logic [7:0] x);
        logic [7:0] n;
        begin
            n = x << 1;
            twice = n;
        end
    endfunction

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        @(posedge clk);
        q <= twice(d);
        @(posedge clk);
    end

endmodule
