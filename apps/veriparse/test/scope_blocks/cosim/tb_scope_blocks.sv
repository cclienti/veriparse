// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti

// The source beside the flattened design, on every input. Each design has 16
// bits of the output: the instance number tells which one diverges.
module tb_scope_blocks;
    localparam int COUNT = 49;
    logic [7:0] x;
    logic [16*COUNT-1:0] q, q_flat;
    int bad = 0;

    scope_blocks source (.x(x), .q(q));
    scope_blocks_flat flat (.x(x), .q(q_flat));

    initial begin
        for (int value = 0; value < 256; value++) begin
            x = 8'(value);
            #1;
            for (int u = 0; u < COUNT; u++)
                if (q[16*u +: 16] !== q_flat[16*u +: 16]) begin
                    $display("u%0d x=%h source=%h flat=%h", u, x, q[16*u +: 16], q_flat[16*u +: 16]);
                    bad++;
                end
        end
        if (bad != 0) $fatal(1, "DIVERGED %0d times", bad);
        $display("EQUIVALENT");
        $finish;
    end
endmodule
