// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
module task_types #(parameter W = 8)
                   (input var logic clk, input logic rst_n,
                    input logic [7:0] data, input logic [7:0] x,
                    output logic [7:0] q, output logic [7:0] r, output logic [7:0] s);
    task automatic inner(input logic [7:0] f = data);
        q <= f;
    endtask

    // 'data' is four bits here and eight in the module: the types below
    // read the argument, also when the call gives an eight-bit signal.
    task automatic narrow(input logic [3:0] data);
        logic [$bits(data)-1:0] t;
        logic [$left(data):$right(data)] u;
        type(data) v;
        logic [$bits({data[1:0], data})-1:0] y;
        t = x + 8'd9;
        u = x - 8'd3;
        v = x ^ 8'h5a;
        y = x + 8'd77;
        inner();
        r <= {t, u} ^ {2'd0, y};
        s <= {v, t};
    endtask

    // Read after a cycle: they are registers of the module.
    task kept(input logic [W-1:0] data);
        logic [$bits(data)-1:0] t;
        logic [$bits(data[2:0])-1:0] z;
        t <= data + 8'd1;
        z <= data;
        inner();
        @(posedge clk);
        r <= t;
        s <= {z, data[4:0]};
    endtask

    // The argument of one task has the name the storage of another takes.
    task named(input logic [7:0] kept_0_data);
        logic [$size(kept_0_data)-1:0] t;
        t <= kept_0_data;
        @(posedge clk);
        if (1) begin
            q <= t ^ kept_0_data;
            return;
        end
        s <= 8'd0;
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        r <= 8'd0;
        s <= 8'd0;
        @(posedge clk);
        forever begin
            narrow(x);
            @(posedge clk);
            kept(x);
            @(posedge clk);
            named(data);
            @(posedge clk);
        end
    end
endmodule
