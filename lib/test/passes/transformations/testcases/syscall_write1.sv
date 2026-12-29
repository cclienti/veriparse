// A system call that writes its argument in a branch that is never taken
// stops nothing: the branch goes, and the loop after it still unrolls.
module syscall_write1;
    int n, got, v, i;
    logic [7:0] mem [4];
    initial begin
        n = 4;
        if (1'b0) got = $sscanf("7", "%d", v);
        for (i = 0; i < n; i = i + 1) mem[i] = 8'd0;
    end
endmodule
