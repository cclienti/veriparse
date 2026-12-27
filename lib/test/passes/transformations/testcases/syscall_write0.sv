// A system call that writes its argument: the argument keeps its name, and
// no value is known after it. $strobe reads its arguments later.
module syscall_write0;
    int n, got;
    logic [7:0] m;
    initial begin
        n = 5;
        m = 8'd3;
        $display("%0d", n);
        $strobe("%0d", m);
        got = $sscanf("7", "%d", n);
        $display("%0d %0d", n, got);
        m = 8'd4;
        $cast(m, n);
        $display("%0d", m);
    end
endmodule
