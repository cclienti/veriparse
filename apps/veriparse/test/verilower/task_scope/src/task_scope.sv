// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
module task_scope(input var logic clk, input logic rst_n,
                  input logic [7:0] data, input logic [7:0] x, input logic [7:0] i,
                  output logic [7:0] q, output logic [7:0] p, output logic [7:0] r,
                  output logic [7:0] s);
    // 'data' and 'i' are the ports here, whoever calls.
    task automatic inner(input logic [7:0] f = data + i);
        q <= f;
        p <= p + data;
    endtask
    task automatic mid;
        inner();
        @(posedge clk);
    endtask
    // A formal and a loop index named as the ports the callee reads.
    task outer(input logic [7:0] data);
        logic [7:0] t;
        t <= data;
        r <= 8'd0;
        for (int i = 0; i < 2; i++) begin
            mid();
            r <= r + t + data;
        end
    endtask
    // A local named as them, and a written one.
    task automatic local_name(input logic [7:0] v);
        logic [7:0] data;
        data = v ^ 8'h55;
        inner();
        s <= data;
    endtask

    // A type that reads such a formal.
    task automatic typed(input logic [3:0] data);
        logic [$bits(data)-1:0] t;
        t = x[3:0];
        inner();
        s <= {t, data};
    endtask

    // Another formal has the first name a renamed one would take.
    task automatic taken(input logic [7:0] data, input logic [7:0] data_0);
        inner();
        s <= data - data_0;
    endtask
    // Unrolled, these loops and branches declare 't' side by side.
    task automatic repeated(input logic [7:0] v);
        begin
            logic [7:0] n;
            n = v;
            for (int k = 0; k < 2; k++) begin logic [7:0] t; t = n + data; n = t; end
            for (int k = 0; k < 2; k++) begin logic [7:0] t; t = n ^ 8'h3c; n = t + 8'd1; end
            repeat (2) begin logic [7:0] t; t = n + 8'd5; n = t; end
            if (1) begin logic [7:0] t; t = n; n = t + 8'd2; end
            s <= n;
        end
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        p <= 8'd0;
        r <= 8'd0;
        s <= 8'd0;
        @(posedge clk);
        forever begin
            outer(x);
            @(posedge clk);
            local_name(x);
            @(posedge clk);
            typed(x[7:4]);
            @(posedge clk);
            taken(x, 8'd3);
            @(posedge clk);
            repeated(x);
            @(posedge clk);
        end
    end
endmodule
