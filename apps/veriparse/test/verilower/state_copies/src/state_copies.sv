// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
module state_copies(input var logic clk, input logic rst_n,
                    input logic [7:0] data, input logic [7:0] x,
                    output logic [7:0] q, output logic [7:0] r, output logic [7:0] s);
    task automatic put(input logic [7:0] a);
        logic [7:0] b;
        logic [7:0] c = a ^ 8'h0f;
        b = a + data;
        a = b - c;
        s <= a ^ c;
    endtask

    // The first statements of the loop run after the reset and at the end of
    // each lap: two states hold them, with their locals and labels.
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        r <= 8'd0;
        s <= 8'd0;
        @(posedge clk);
        forever begin
            if (x[0]) begin
                logic [7:0] t;
                t = data + 8'd1;
                q <= t;
            end
            if (x[1]) begin
                automatic logic [7:0] u = data ^ x;
                automatic logic [7:0] v = u + 8'd3;
                u = u + v;
                r <= u;
                put(u);
            end
            @(posedge clk);
            if (x[2]) q <= q + 8'd1;
            @(posedge clk);
        end
    end
endmodule
