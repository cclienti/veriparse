// A system function that writes its argument is called for that write: the
// call stays when the value it returns is never read. The plain dead
// assignment beside it goes.
module sv_deadcode_syscall0(output int n, output int k);
    int got, dead;

    initial begin
        int unused = $sscanf("9", "%d", k);
        dead = 1;
        got = $sscanf("7", "%d", n);
    end
endmodule
