// The variable that takes the value of a system function which writes its
// argument stays whole: the plain assignment beside the call is kept with
// its declaration, and so is a declaration whose initial value is the call.
module sv_deadcode_syscall1(output int n, output int k);
    int got, dead;

    initial begin
        int unused = $sscanf("9", "%d", k);
        unused = 0;
        dead = 1;
        got = 0;
        got = $sscanf("7", "%d", n);
    end
endmodule
