// Size cast whose casting_type is a constant function call (IEEE 1800-2017
// §6.24.1; A.8.4 constant_primary admits constant_function_call, which
// covers system_tf_call per A.8.2): `$clog2(N)'(x)`, `f(N)'(x)`,
// `pkg::f(N)'(x)`.

package sv_cast2_pkg;
    function automatic integer width(input integer n);
        return n + 1;
    endfunction
endpackage

module sv_cast2 #(parameter N = 16)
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
    assign c = sv_cast2_pkg::width(N)'(x);
    assign d = $clog2(N)'(half(N)'(x));

endmodule
