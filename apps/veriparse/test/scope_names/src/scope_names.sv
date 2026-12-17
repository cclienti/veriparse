// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti

// The same few names declared in every kind of scope (IEEE 1800-2017 §23.9).
// Each output is computed by one kind.
module scope_names (
    input logic [7:0] x,
    output logic [7:0] y_function,
    output logic [7:0] y_localparam,
    output logic [7:0] y_block,
    output logic [7:0] y_index,
    output logic [7:0] y_enum,
    output logic [7:0] y_type,
    output logic [7:0] y_branch,
    output logic [7:0] y_generate,
    output logic [7:0] y_loop
);
    localparam P = 3;
    localparam i = 5;
    typedef enum logic [1:0] {A, B, C} e_t;
    logic [7:0] t;
    assign t = x + 8'd3;

    function automatic logic [7:0] f(input logic [7:0] x);
        localparam P = 9;
        return x ^ P;
    endfunction
    function automatic logic [7:0] g(input logic [7:0] P);
        logic [7:0] x;
        x = P + 8'd1;
        return x;
    endfunction
    assign y_function = f(x) + g(t) + P;

    always_comb begin
        localparam P = 4;
        y_localparam = x + P;
        begin
            localparam P = 6;
            y_localparam = y_localparam ^ P;
        end
        y_localparam = y_localparam + P;
    end

    always_comb begin
        begin
            logic [7:0] P;
            P = x;
            y_block = P + 8'd1;
        end
        y_block = y_block + P;
    end

    always_comb begin
        y_index = x;
        for (int i = 0; i < 3; i++) y_index = y_index + 8'(i);
        y_index = y_index + i;
    end

    always_comb begin
        begin
            logic [7:0] C;
            C = x;
            y_enum = C + 8'd1;
        end
        y_enum = y_enum + C;
    end

    always_comb begin
        begin
            logic [3:0] t;
            logic [$bits(t)-1:0] u;
            t = x[3:0];
            u = x[7:4];
            y_type = {t, u};
        end
        y_type = y_type + t;
    end

    always_comb begin
        if (P == 3) begin
            logic [7:0] t;
            t = x ^ 8'h5a;
            y_branch = t;
        end
        y_branch = y_branch + t;
    end

    logic [7:0] w;
    if (P == 3) begin : sel
        logic [7:0] P;
        assign P = x;
        assign w = P + 8'd1;
    end
    assign y_generate = w + P;

    logic [7:0] a[2];
    for (genvar k = 0; k < 2; k++) begin : first
        logic [7:0] t;
        assign t = x + k;
        assign a[k] = t;
    end
    for (genvar k = 0; k < 1; k++) begin : second
        logic [7:0] t;
        assign t = a[0] ^ a[1];
        assign y_loop = t + first[1].t;
    end
endmodule
