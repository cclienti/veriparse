module no_unroll_err1 (
    input logic [3:0] a,
    output logic [3:0] y
);

    integer i;

    always_comb begin
        y = 4'd0;
        (* veriparse_no_unroll *)
        begin
            for(i = 0; i < 4; i = i + 1) y[i] = a[3 - i];
        end
    end

endmodule
