// A size cast sized by a constant function call folds to a literal width
// at the instance parameters: `$clog2(N)`, a local function and a
// package-scoped function (IEEE 1800-2017 §6.24.1, A.8.4).

package size_cast_call0_pkg;
    function automatic integer width(input integer n);
        return n + 1;
    endfunction
endpackage

module size_cast_call0 #(parameter N = 16)
    (input logic [31:0] x,
     output logic [31:0] a,
     output logic [31:0] b,
     output logic [31:0] c,
     output logic [31:0] d);

    function automatic integer half(input integer n);
        return n / 2;
    endfunction

    assign a = $clog2(N)'(x);
    assign b = half(N)'(x);
    assign c = size_cast_call0_pkg::width(N)'(x);
    assign d = $clog2(N)'(half(N)'(x));

endmodule
