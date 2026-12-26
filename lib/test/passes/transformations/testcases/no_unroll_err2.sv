module no_unroll_err2 (
    input logic [3:0] a,
    output logic [3:0] y
);

    integer i;

    always_comb begin
        y = 4'd0;
        (* veriparse_no_unroll *)
        if(a[0]) y = a;
    end

endmodule
