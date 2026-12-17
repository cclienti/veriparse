// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti

// `pkg::x` is the declaration of the package, also where a block, a loop, a
// subroutine or a generate block declares an `x` (IEEE 1800-2017 §26.3).
// Each output reads one kind.
package base_pkg;
    localparam B = 3;
    localparam W = 4;
endpackage

package scope_pkg;
    localparam P = 5;
    localparam Q = P + 1;
    typedef logic [2:0] w_t;
    function automatic logic [7:0] add(input logic [7:0] x);
        return x + P;
    endfunction
    // The arguments hide the two constants of those names.
    function automatic logic [7:0] mix(input logic [7:0] P, input logic [7:0] B);
        return ((P ^ scope_pkg::P) + base_pkg::B) ^ B;
    endfunction
    task automatic twice(input logic [7:0] v, output logic [7:0] r);
        r = v << 1;
    endtask
endpackage

module scope_packages (
    input logic [7:0] x,
    output logic [7:0] y_localparam,
    output logic [7:0] y_variable,
    output logic [7:0] y_index,
    output logic [7:0] y_depends,
    output logic [7:0] y_function,
    output logic [7:0] y_task,
    output logic [7:0] y_generate,
    output logic [7:0] y_size,
    output logic [7:0] y_type,
    output logic [7:0] y_call
);
    import scope_pkg::mix;

    always_comb begin
        begin
            localparam P = 9;
            y_localparam = x + P + scope_pkg::P;
        end
    end

    always_comb begin
        begin
            logic [7:0] P;
            P = x ^ 8'h21;
            y_variable = P + scope_pkg::P;
        end
    end

    always_comb begin
        y_index = x;
        for (int P = 0; P < 3; P++) y_index = y_index + P + scope_pkg::P;
    end

    always_comb begin
        begin
            logic [7:0] P;
            P = x;
            y_depends = P + scope_pkg::Q + scope_pkg::add(P);
        end
    end

    function automatic logic [7:0] local_add(input logic [7:0] P);
        return P + scope_pkg::P;
    endfunction
    assign y_function = local_add(x);

    always_comb begin
        begin
            logic [7:0] twice;
            scope_pkg::twice(x, twice);
            y_task = twice + 1;
        end
    end

    if (1) begin : g
        logic [7:0] P;
        assign P = x + 8'd7;
        assign y_generate = P ^ scope_pkg::P;
    end

    always_comb begin
        begin
            localparam W = 2;
            logic [base_pkg::W-1:0] four;
            logic [W-1:0] two;
            four = x;
            two = x;
            y_size = {four, two};
        end
    end

    always_comb begin
        begin
            logic [7:0] w_t;
            w_t = x;
            y_type = w_t + $bits(scope_pkg::w_t) + $bits(w_t);
        end
    end

    assign y_call = mix(x, 8'h30);
endmodule
