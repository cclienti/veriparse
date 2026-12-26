module no_unroll_loops0 (
    input logic clk,
    input logic a,
    output logic q
);

    integer i;

    initial begin
        (* veriparse_no_unroll *)
        for(i = 0; i < 4; i = i + 1) @(posedge clk);
        (* veriparse_no_unroll *)
        repeat(4) @(posedge clk);
        (* veriparse_no_unroll *)
        while(a) @(posedge clk);
        (* veriparse_no_unroll *)
        do @(posedge clk); while(a);
        (* veriparse_no_unroll *)
        forever begin
            @(posedge clk);
            q <= a;
        end
    end

endmodule
