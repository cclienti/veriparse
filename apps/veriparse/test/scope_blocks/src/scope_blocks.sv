// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti

// One small design for each way two scopes can declare the same name
// (IEEE 1800-2017 §23.9, ADR-0030), and a top module that holds them all.

// A constant branch in a block that has the name.
module scope_c1(input logic [7:0] x, output logic [7:0] q);
    always_comb begin
        logic [7:0] t;
        t = x;
        if (1) begin
            logic [7:0] t;
            t = x + 8'd5;
        end
        q = t;
    end
endmodule

// Two constant branches.
module scope_c2(input logic [7:0] x, output logic [7:0] q);
    always_comb begin
        logic [7:0] v;
        v = x;
        if (1) begin
            logic [7:0] t;
            t = v + 8'd5;
            v = t;
        end
        if (1) begin
            logic [7:0] t;
            t = v ^ 8'd9;
            v = t;
        end
        q = v;
    end
endmodule

// Two loops.
module scope_c3(input logic [7:0] x, output logic [7:0] q);
    always_comb begin
        logic [7:0] v;
        v = x;
        for (int i = 0; i < 2; i++) begin
            logic [7:0] t;
            t = v + 8'd5;
            v = t;
        end
        for (int i = 0; i < 2; i++) begin
            logic [7:0] t;
            t = v ^ 8'd9;
            v = t + 1;
        end
        q = v;
    end
endmodule

// A repeat.
module scope_c4(input logic [7:0] x, output logic [7:0] q);
    always_comb begin
        logic [7:0] v;
        v = x;
        repeat (2) begin
            logic [7:0] t;
            t = v + 8'd5;
            v = t;
        end
        q = v;
    end
endmodule

// A block and a signal.
module scope_c5(input logic [7:0] x, output logic [7:0] q);
    logic [7:0] t;
    assign t = x + 8'd3;
    always_comb begin
        if (1) begin
            logic [7:0] t;
            t = x;
            q = t;
        end
        q = q + t;
    end
endmodule

// A localparam of a block.
module scope_c6(input logic [7:0] x, output logic [7:0] q);
    localparam P = 3;
    always_comb begin
        begin
            localparam P = 4;
            q = x + P;
        end
        q = q + P;
    end
endmodule

// A type that reads the name.
module scope_c7(input logic [7:0] x, output logic [7:0] q);
    logic [7:0] t;
    assign t = x + 8'd3;
    always_comb begin
        begin
            logic [3:0] t;
            logic [$bits(t)-1:0] u;
            t = x[3:0];
            u = x[7:4];
            q = {t, u};
        end
        q = q + t;
    end
endmodule

// A constant branch in a function.
module scope_c8(input logic [7:0] x, output logic [7:0] q);
    function automatic logic [7:0] f(input logic [7:0] v);
        logic [7:0] t;
        t = v;
        if (1) begin
            logic [7:0] t;
            t = v + 8'd5;
        end
        return t;
    endfunction
    assign q = f(x);
endmodule

// Two blocks, two types.
module scope_c10(input logic [7:0] x, output logic [7:0] q);
    always_comb begin
        begin
            logic [7:0] t;
            t = x;
            q = t;
        end
        begin
            logic [3:0] t;
            t = x[7:4];
            q = q + t;
        end
    end
endmodule

// A signal with the name a copy would take.
module scope_c11(input logic [7:0] x, output logic [7:0] q);
    logic [7:0] t_i_0;
    assign t_i_0 = x + 8'd3;
    always_comb begin
        q = x;
        for (int i = 0; i < 2; i++) begin
            logic [7:0] t;
            t = q + 8'd1;
            q = t + t_i_0;
        end
    end
endmodule

// A loop index and a localparam.
module scope_c12(input logic [7:0] x, output logic [7:0] q);
    localparam i = 5;
    always_comb begin
        q = x;
        for (int i = 0; i < 2; i++) begin
            q = q + i;
        end
        q = q + i;
    end
endmodule

// A generate loop.
module scope_c13(input logic [7:0] x, output logic [7:0] q);
    genvar g;
    for (g = 0; g < 1; g++) begin : b
        logic [7:0] t;
        assign t = x + 8'd1;
    end
    logic [7:0] t;
    assign t = x;
    assign q = t ^ b[0].t;
endmodule

// An argument and a localparam.
module scope_g1(input logic [7:0] x, output logic [7:0] q);
    localparam P = 3;
    function automatic logic [7:0] f(input logic [7:0] P);
        return P + 8'd1;
    endfunction
    assign q = f(x) + P;
endmodule

// A local of a function.
module scope_g2(input logic [7:0] x, output logic [7:0] q);
    localparam P = 3;
    function automatic logic [7:0] f(input logic [7:0] v);
        logic [7:0] P;
        P = v ^ 8'd5;
        return P + 8'd1;
    endfunction
    assign q = f(x) + P;
endmodule

// A localparam of a function.
module scope_g3(input logic [7:0] x, output logic [7:0] q);
    localparam P = 3;
    function automatic logic [7:0] f(input logic [7:0] v);
        localparam P = 9;
        return v + P;
    endfunction
    assign q = f(x) + P;
endmodule

// A localparam of a generate loop.
module scope_g4(input logic [7:0] x, output logic [7:0] q);
    localparam P = 3;
    for (genvar g = 0; g < 1; g++) begin : b
        localparam P = 9;
        assign q = x + P;
    end
endmodule

// A localparam of a generate block.
module scope_g5(input logic [7:0] x, output logic [7:0] q);
    localparam P = 3;
    if (1) begin : b
        localparam P = 9;
        assign q = x + P;
    end
endmodule

// A signal of a generate block.
module scope_g6(input logic [7:0] x, output logic [7:0] q);
    localparam P = 3;
    logic [7:0] a;
    if (1) begin : b
        logic [7:0] P;
        assign P = x;
        assign a = P + 1;
    end
    assign q = a + P;
endmodule

// A local and a localparam.
module scope_g7(input logic [7:0] x, output logic [7:0] q);
    localparam P = 3;
    always_comb begin
        begin
            logic [7:0] P;
            P = x;
            q = P + 8'd1;
        end
        q = q + P;
    end
endmodule

// A local and an enumerator.
module scope_g8(input logic [7:0] x, output logic [7:0] q);
    typedef enum logic [1:0] {A, B, C} e;
    always_comb begin
        begin
            logic [7:0] C;
            C = x;
            q = C + 8'd1;
        end
        q = q + C;
    end
endmodule

// Paths into two blocks.
module scope_g9(input logic [7:0] x, output logic [7:0] q);
    always_comb begin : o
        begin : blk
            logic [7:0] t;
            t = x;
        end
        begin : blk2
            logic [7:0] t;
            t = x + 1;
        end
        q = blk.t ^ blk2.t;
    end
endmodule

// A loop index and a signal.
module scope_g10(input logic [7:0] x, output logic [7:0] q);
    logic [7:0] i;
    assign i = x ^ 8'd7;
    logic [7:0] s;
    always_comb begin
        s = x;
        for (int i = 0; i < 3; i++) s = s + i;
    end
    assign q = s + i;
endmodule

// Two generate loops.
module scope_g11(input logic [7:0] x, output logic [7:0] q);
    logic [7:0] a[2];
    for (genvar g = 0; g < 2; g++) begin : b
        logic [7:0] t;
        assign t = x + g;
        assign a[g] = t;
    end
    for (genvar g = 0; g < 1; g++) begin : c
        logic [7:0] t;
        assign t = a[0] ^ a[1];
        assign q = t + b[1].t;
    end
endmodule

// A local and a type.
module scope_g12(input logic [7:0] x, output logic [7:0] q);
    typedef logic [7:0] T;
    always_comb begin
        begin
            logic [3:0] T;
            T = x[3:0];
            q = T;
        end
        q = q + T'(x);
    end
endmodule

// A localparam at the head of a process.
module scope_g13(input logic [7:0] x, output logic [7:0] q);
    localparam P = 3;
    logic [7:0] y;
    always_comb begin
        localparam P = 4;
        y = x + P;
    end
    assign q = y + P;
endmodule

// Two localparams of a function.
module scope_g14(input logic [7:0] x, output logic [7:0] q);
    function automatic logic [7:0] f(input logic [7:0] v);
        begin
            localparam P = 4;
            v = v + P;
        end
        begin
            localparam P = 6;
            v = v ^ P;
        end
        return v;
    endfunction
    assign q = f(x);
endmodule

// Two localparams of a process.
module scope_g15(input logic [7:0] x, output logic [7:0] q);
    always_comb begin
        q = x;
        begin
            localparam P = 4;
            q = q + P;
        end
        begin
            localparam P = 6;
            q = q ^ P;
        end
    end
endmodule

// A variable that keeps its value from one iteration to the next.
module scope_l1(input logic [7:0] x, output logic [7:0] a, b);
    always_comb begin
        a = 0;
        for (int i=0;i<3;i++) begin
            logic [7:0] t;
            if (i==0) t = x;
            a = a + t;
        end
    end
    always_comb begin
        b = 0;
        repeat(3) begin
            logic [7:0] t;
            t = x + b;
            b = t ^ 8'h11;
        end
    end
endmodule

// Named blocks under a loop.
module scope_l2(input logic [7:0] x, output logic [7:0] a, b);
    always_comb begin
        a = 0;
        for (int i=0;i<3;i++) if (x[i]) begin : blk
            logic [7:0] t;
            t = x + i;
            a = a + t;
        end
    end
    always_comb begin
        b = 0;
        repeat(3) if (x[0]) begin : blk2
            logic [7:0] t;
            t = x + b;
            b = t ^ 8'h11;
        end
    end
endmodule

// Initial values, and a signal with the name of a copy.
module scope_l3(input logic [7:0] x, output logic [7:0] a, b);
    logic [7:0] t_i_0;
    assign t_i_0 = x ^ 8'h55;
    always_comb begin
        a = t_i_0;
        for (int i=0;i<3;i++) begin
            automatic logic [7:0] t = x + i;
            a = a + t;
        end
    end
    always_comb begin
        b = 1;
        repeat(3) begin
            automatic logic [7:0] t = b + 1;
            t = t ^ x;
            b = t + 3;
        end
    end
endmodule

// Nested generate loops, read through their paths.
module scope_l4(input logic [7:0] x, output logic [7:0] a, b);
    wire [7:0] t_i_0 = x ^ 8'h55;
    for (genvar i=0;i<2;i++) begin : g
        logic [7:0] t;
        assign t = x + i;
        for (genvar j=0;j<2;j++) begin : h
            logic [7:0] t;
            assign t = x * j + i;
        end
    end
    assign a = g[0].t ^ g[1].h[1].t ^ t_i_0;
    assign b = g[1].t + g[0].h[0].t + g[0].h[1].t;
endmodule

// A break.
module scope_l5(input logic [7:0] x, output logic [7:0] a, b);
    always_comb begin
        a = 0;
        for (int i=0;i<4;i++) begin
            logic [7:0] t;
            t = x >> i;
            if (t[0]) break;
            a = a + t;
        end
    end
    always_comb begin
        b = 0;
        repeat(4) begin
            logic [7:0] t;
            t = b + 5;
            if (t > x) break;
            b = t;
        end
    end
endmodule

// A loop in the alternatives of a generate conditional.
module scope_l6(input logic [7:0] x, output logic [7:0] a, b);
    wire [7:0] t_i_0 = x ^ 8'h55;
    if (1) begin : s
        for (genvar i=0;i<2;i++) begin : g
            logic [7:0] t;
            assign t = x + i;
        end
    end else begin : s
        for (genvar i=0;i<2;i++) begin : g
            logic [7:0] t;
            assign t = x - i;
        end
    end
    assign a = s.g[0].t ^ t_i_0;
    assign b = s.g[1].t;
endmodule

// A constant call of a function whose locals are narrow.
module scope_e1(input logic [7:0] x, output logic [7:0] a, b);
    function automatic logic [7:0] f(input logic [7:0] i);
        logic [7:0] r;
        r = 0;
        if (i[0]) begin
            r = 1;
        end else begin
            logic [3:0] k;
            k = (8'd194 ^ 30);
            r = r ^ (k + 1);
        end
        return r;
    endfunction
    function automatic logic [7:0] g(input logic [7:0] i);
        logic [3:0] k;
        k = (8'd194 ^ 30);
        return k + i;
    endfunction
    assign a = x + f(2);
    assign b = x + g(2);
endmodule

// A local and an interface port.
interface bus_i1_if;
    logic [7:0] d;
    logic [7:0] e;
endinterface
module sub1 (bus_i1_if p, input logic [7:0] x, output logic [7:0] a);
    always_comb begin
        begin
            logic [7:0] p;
            p = x + 1;
            a = p;
        end
        a = a ^ p.d;
    end
    assign p.e = x + 7;
endmodule
module scope_i1 (input logic [7:0] x, output logic [7:0] a, b);
    bus_i1_if bus();
    assign bus.d = x + 8'd3;
    assign b = bus.e;
    sub1 s(.p(bus), .x(x), .a(a));
endmodule

// A local of the interface.
interface bus_i2_if;
    logic [7:0] d;
    logic [7:0] t;
    assign t = d + 1;
    logic [7:0] u;
    always_comb begin : blk
        logic [7:0] d;
        d = t ^ 8'h55;
        u = d;
    end
endinterface
module scope_i2 (input logic [7:0] x, output logic [7:0] a, b);
    bus_i2_if bus();
    assign bus.d = x;
    always_comb begin
        begin
            logic [7:0] bus_d;
            bus_d = x + 1;
            a = bus_d;
        end
        a = a ^ bus.d;
    end
    assign b = bus.u;
endmodule

// A function of the interface.
interface bus_i3_if;
    logic [7:0] d;
    function automatic logic [7:0] get(input logic [7:0] x);
        logic [7:0] t;
        t = x + d;
        return t;
    endfunction
endinterface
module sub3 (bus_i3_if p, input logic [7:0] x, output logic [7:0] a, b);
    logic [7:0] t;
    assign t = x ^ 8'h0f;
    localparam P = 9;
    always_comb begin
        begin
            logic [7:0] d;
            d = x + 2;
            a = p.get(d);
        end
        a = a + t + P;
    end
    assign b = p.get(t);
endmodule
module scope_i3 (input logic [7:0] x, output logic [7:0] a, b);
    bus_i3_if bus();
    assign bus.d = x + 8'd3;
    sub3 s(.p(bus), .x(x), .a(a), .b(b));
endmodule

// A structure and an index with the name of an interface.
interface bus_i5_if;
    logic [7:0] d;
endinterface
module scope_i5 (input logic [7:0] x, output logic [7:0] a, b);
    bus_i5_if bus();
    assign bus.d = x + 3;
    always_comb begin
        begin
            struct packed {logic [7:0] d;
            } bus;
            bus.d = x;
            a = bus.d;
        end
        a = a ^ {bus.d[0], bus.d[7:1]};
    end
    always_comb begin
        b = 0;
        for (int bus = 0; bus < 2; bus++) b = b + bus;
        b = b + bus.d;
    end
endmodule

// Blocks and a loop in a function of the interface.
interface bus_i6_if;
    logic [7:0] d;
    function automatic logic [7:0] get(input logic [7:0] x);
        logic [7:0] r;
        begin
            logic [7:0] d;
            d = x + 1;
            r = d;
        end
        r = r ^ d;
        for (int i = 0; i < 3; i++) begin
            logic [7:0] x;
            x = i + 1;
            r = r + x;
        end
        return r + x;
    endfunction
endinterface
module sub6 (bus_i6_if p, input logic [7:0] x, output logic [7:0] a, b);
    assign a = p.get(x);
    assign b = p.get(a);
endmodule
module scope_i6 (input logic [7:0] x, output logic [7:0] a, b);
    bus_i6_if bus();
    assign bus.d = x + 8'd3;
    sub6 s(.p(bus), .x(x), .a(a), .b(b));
endmodule

// Localparams of a function of the interface.
interface bus_i7_if;
    logic [7:0] d;
    function automatic logic [7:0] get(input logic [7:0] x);
        localparam K = 2;
        logic [7:0] r;
        r = x + K;
        begin
            localparam K = 5;
            r = r ^ (d + K);
        end
        return r + K;
    endfunction
endinterface
module sub7 (bus_i7_if p, input logic [7:0] x, output logic [7:0] a, b);
    localparam K = 7;
    assign a = p.get(x);
    assign b = p.get(a) + K;
endmodule
module scope_i7 (input logic [7:0] x, output logic [7:0] a, b);
    bus_i7_if bus();
    assign bus.d = x + 8'd3;
    sub7 s(.p(bus), .x(x), .a(a), .b(b));
endmodule

// Arguments declared in the body.
interface bus_i10_if;
    logic [7:0] d;
    logic [7:0] w;
    function automatic [7:0] get;
        input [7:0] d;
        input [7:0] v;
        reg [7:0] t;
        begin
            t = d ^ v;
            get = t + w;
        end
    endfunction
endinterface
module sub10 (bus_i10_if p, input logic [7:0] x, output logic [7:0] a, b);
    logic [7:0] t;
    assign t = x + 9;
    assign a = p.get(x, t);
    assign b = p.get(a, p.d);
endmodule
module scope_i10 (input logic [7:0] x, output logic [7:0] a, b);
    bus_i10_if bus();
    assign bus.d = x + 8'd3;
    assign bus.w = x ^ 8'h3c;
    sub10 s(.p(bus), .x(x), .a(a), .b(b));
endmodule

// Arguments with the names of signals of the interface.
interface bus_i11_if;
    logic [7:0] d;
    logic [7:0] w;
    logic [7:0] e;
    assign e = 8'hff;
    function automatic [7:0] get;
        input [7:0] d;
        input [7:0] e;
        reg [7:0] t;
        begin
            t = d ^ e;
            get = t + w;
        end
    endfunction
endinterface
module sub11 (bus_i11_if p, input logic [7:0] x, output logic [7:0] a, b);
    logic [7:0] t;
    assign t = x + 9;
    assign a = p.get(x, t);
    assign b = p.get(a, p.d);
endmodule
module scope_i11 (input logic [7:0] x, output logic [7:0] a, b);
    bus_i11_if bus();
    assign bus.d = x + 8'd3;
    assign bus.w = x ^ 8'h3c;
    sub11 s(.p(bus), .x(x), .a(a), .b(b));
endmodule

// A process of a generate loop, in a named block.
module scope_n1(input logic [7:0] x, output logic [7:0] a, b);
  logic [7:0] v[2];
  for (genvar g = 0; g < 2; g++) begin : gl
    always_comb begin : pb logic [7:0] q; q = x + g; v[g] = q; end
  end
  assign a = v[0] ^ v[1]; assign b = v[1] + 1;
endmodule

// The same, read through its path.
module scope_n2(input logic [7:0] x, output logic [7:0] a, b);
  logic [7:0] v[2];
  for (genvar g = 0; g < 2; g++) begin : gl
    always_comb begin : pb logic [7:0] q; q = x + g; v[g] = q; end
    logic [7:0] pq; assign pq = pb.q;
  end
  assign a = v[0] ^ v[1]; assign b = gl[0].pq;
endmodule

// Paths that start inside an iteration.
module scope_n3(input logic [7:0] x, output logic [7:0] a, b);
  logic [7:0] v[2], w[2];
  for (genvar g = 0; g < 2; g++) begin : gl
    always_comb begin : pb logic [7:0] q; q = x + g; v[g] = q;
      for (int k = 0; k < 2; k++) begin : lp if (x[k]) begin : c logic [7:0] z; z = q + k; v[g] = z; end end end
    assign w[g] = pb.q;
  end
  assign a = v[0] ^ v[1] ^ w[1]; assign b = w[0] + w[1];
endmodule

// A block beside its reader in a generate loop.
module scope_n4(input logic [7:0] x, output logic [7:0] a, b);
  logic [7:0] w[2];
  for (genvar g = 0; g < 2; g++) begin : gl
    if (1) begin : s logic [7:0] t; assign t = x + g; end
    assign w[g] = s.t;
  end
  assign a = w[0]; assign b = w[1];
endmodule

// A loop read from the loop around it.
module scope_n5(input logic [7:0] x, output logic [7:0] a, b);
  logic [7:0] w[2];
  for (genvar g = 0; g < 2; g++) begin : gl
    for (genvar h = 0; h < 2; h++) begin : s logic [7:0] t; assign t = x + g + h; end
    assign w[g] = s[1].t;
  end
  assign a = w[0]; assign b = w[1];
endmodule

// One label in many generate blocks.
module scope_n6(input logic [7:0] x, output logic [7:0] a, b);
  logic [7:0] w[2], v[2];
  for (genvar g = 0; g < 2; g++) begin
    if (g == 0) begin : s logic [7:0] t; assign t = x + g; end
    else begin : s logic [7:0] t; assign t = x ^ 8'h55; end
    if (1) begin : r if (1) begin : s logic [7:0] t; assign t = x - 3; assign v[g] = s.t; end assign w[g] = s.t; end
    always_comb begin : pb logic [7:0] q; q = s.t + 1; end
  end
  for (genvar g = 0; g < 2; g++) begin : k
    always_comb begin : pb logic [7:0] q; q = x * 3 + g; end
    logic [7:0] kq; assign kq = pb.q;
    for (genvar h = 0; h < 2; h++) begin : j
      always_comb begin : pb logic [7:0] q; q = x * 5 + h; end
      logic [7:0] u, jq; assign u = pb.q ^ k[0].kq; assign jq = pb.q;
    end
  end
  assign a = w[0] + v[0] + k[1].j[0].u; assign b = w[1] ^ v[1] ^ k[0].j[1].jq ^ k[1].kq;
endmodule

// One label in two processes, and in two loops.
module scope_n7(input logic [7:0] x, output logic [7:0] a, b);
  logic [7:0] w[2], v[2];
  if (1) begin : s always_comb begin : pb logic [7:0] q; q = x + 1; w[0] = q; end end
  if (1) begin : t always_comb begin : pb logic [7:0] q; q = x * 2; w[1] = q; end end
  always_comb begin : pr
    v[0] = x; v[1] = 1;
    for (int i = 0; i < 2; i++) if (x[i]) begin : c logic [7:0] z; z = v[0] + i; v[0] = z; if (x[3]) disable c; v[1] = z; end
    for (int i = 0; i < 2; i++) if (x[i+1]) begin : c logic [7:0] z; z = v[1] + i; v[1] = z; if (x[4]) disable c; v[0] = z; end
  end
  assign a = w[0] ^ v[0] ^ w[0]; assign b = w[1] + v[1] + w[1];
endmodule

// The same block name in two unnamed generate regions: not alternatives.
module scope_r1(input logic [7:0] x, output logic [7:0] a, b);
    if (1) begin
        if (1) begin : g
            localparam K = 1;
            logic [7:0] t;
            assign t = x + K;
        end
        assign a = g.t;
    end
    if (1) begin
        if (1) begin : g
            localparam K = 2;
            logic [7:0] t;
            assign t = x + K;
        end
        assign b = g.t;
    end
endmodule

// The same process in two unnamed generate loops.
module scope_r2(input logic [7:0] x, output logic [7:0] a, b);
    for (genvar i = 0; i < 1; i++) begin
        always_comb begin : p
            logic [7:0] t;
            t = x + 8'd1;
            a = t;
        end
    end
    for (genvar i = 0; i < 1; i++) begin
        always_comb begin : p
            logic [7:0] t;
            t = x + 8'd2;
            b = t;
        end
    end
endmodule

// A process in a generate block whose label is also a signal of the module.
module scope_r3_leaf(input logic [7:0] x, output logic [7:0] y);
    logic [7:0] pb;
    assign pb = x;
    if (1) begin : g
        always_comb begin : pb
            logic [7:0] w;
            w = x + 8'd2;
            y = w;
        end
    end
endmodule
module scope_r3(input logic [7:0] x, output logic [7:0] a, b);
    scope_r3_leaf u (.x(x), .y(a));
    assign b = a;
endmodule

// The same with one label in two generate blocks.
module scope_r4_leaf(input logic [7:0] x, output logic [7:0] y, z);
    if (1) begin : s
        always_comb begin : pb
            logic [7:0] w;
            w = x + 8'd2;
            y = w;
        end
    end
    if (1) begin : t
        always_comb begin : pb
            logic [7:0] w;
            w = x + 8'd5;
            z = w;
        end
    end
endmodule
module scope_r4(input logic [7:0] x, output logic [7:0] a, b);
    logic [7:0] y, z;
    scope_r4_leaf u (.x(x), .y(y), .z(z));
    assign a = y ^ y ^ z;
    assign b = z;
endmodule

// A path to a local whose name a function of an interface also uses.
interface scope_r5_if;
    logic [7:0] k;
    assign k = 8'd7;
    function automatic logic [7:0] get(input logic [7:0] v);
        logic [7:0] t;
        t = v ^ k;
        return t;
    endfunction
endinterface
module scope_r5_leaf(scope_r5_if p, input logic [7:0] x, output logic [7:0] y);
    always_comb begin : blk
        logic [7:0] t;
        t = x + 8'd3;
        y = p.get(x) + t;
    end
endmodule
module scope_r5(input logic [7:0] x, output logic [7:0] a, b);
    scope_r5_if i ();
    scope_r5_leaf u (.p(i), .x(x), .y(a));
    assign b = x + 8'd3;
endmodule

// A path into the selected branch, when another has the same inner block.
module scope_r6_leaf #(parameter P = 0)(input logic [7:0] x, output logic [7:0] y);
    if (P == 0) begin : a
        if (1) begin : g
            logic [7:0] t;
            assign t = x + 8'd1;
            assign y = t;
        end
    end else begin : b
        if (1) begin : g
            logic [7:0] t;
            assign t = x + 8'd2;
            assign y = t;
        end
    end
endmodule
module scope_r6(input logic [7:0] x, output logic [7:0] a, b);
    scope_r6_leaf #(.P(1)) u (.x(x), .y(a));
    assign b = u.b.g.t;
endmodule

// The arms of a generate case are alternatives: one path, one name.
module scope_r7(input logic [7:0] x, output logic [7:0] a, b);
    localparam C = 2;
    logic [7:0] t;
    assign t = x;
    case (C)
        1: begin : g
            logic [7:0] t;
            assign t = x + 8'd1;
        end
        2: begin : g
            logic [7:0] t;
            assign t = x + 8'd2;
        end
        default: begin : g
            logic [7:0] t;
            assign t = x + 8'd3;
        end
    endcase
    assign a = g.t;
    assign b = t;
endmodule

// A block of the module and one hidden in an unnamed region: the path reads
// the first (§27.6), and so does the one of a process.
module scope_r8(input logic [7:0] x, output logic [7:0] a, b);
    logic [7:0] c, d;
    if (1) begin
        if (1) begin : g
            logic [7:0] t;
            assign t = x + 8'd1;
        end
        always_comb begin : p
            logic [7:0] t;
            t = x + 8'd2;
            c = t;
        end
    end
    if (1) begin : g
        logic [7:0] t;
        assign t = x + 8'd3;
    end
    always_comb begin : p
        logic [7:0] t;
        t = x + 8'd4;
        d = t;
    end
    assign a = g.t ^ c;
    assign b = p.t ^ d ^ x;
endmodule

// The same in an instance, with the hidden block left out.
module scope_r9_leaf #(parameter D = 0)(input logic [7:0] x, output logic [7:0] y, z);
    always_comb begin : p
        logic [7:0] t;
        t = x + 8'd1;
        y = t;
    end
    if (D) begin
        always_comb begin : p
            logic [7:0] t;
            t = x + 8'd2;
            z = t;
        end
    end else assign z = x;
endmodule
module scope_r9(input logic [7:0] x, output logic [7:0] a, b);
    logic [7:0] y0, z0, y1, z1;
    scope_r9_leaf #(.D(0)) u (.x(x), .y(y0), .z(z0));
    scope_r9_leaf #(.D(1)) v (.x(x), .y(y1), .z(z1));
    assign a = y0 ^ y0 ^ z0;
    assign b = y1 ^ z1;
endmodule

// A generate block inside another and a process of the module with one
// label: a path from another module reads the generate block.
module scope_r10_leaf(input logic [7:0] x, output logic [7:0] a, b);
always_comb begin : p logic [7:0] t; t = x + 2; b = t; end
if (1) begin : g if (1) begin : p logic [7:0] t; assign t = x + 1; assign a = t; end end
endmodule
module scope_r10(input logic [7:0] x, output logic [7:0] a, b);
logic [7:0] a0, b0;
scope_r10_leaf u(.x(x), .a(a0), .b(b0));
assign a = u.g.p.t ^ a0; assign b = b0 ^ b0 ^ x;
endmodule

// A block at one path in both arms of a conditional, and a deeper one with
// its label in one of the arms.
module scope_r11_leaf #(parameter A = 0)(input logic [7:0] x, output logic [7:0] y);
if (A) begin : a if (1) begin : s logic [7:0] t; assign t = x + 1; end assign y = s.t; end
else begin : a
  if (1) begin : b if (1) begin : s logic [7:0] t; assign t = x + 2; end end
  if (1) begin : s logic [7:0] t; assign t = x + 3; end
  assign y = s.t ^ b.s.t;
end
endmodule
module scope_r11(input logic [7:0] x, output logic [7:0] a, b);
logic [7:0] y0, y1;
scope_r11_leaf #(.A(0)) u(.x(x), .y(y0));
scope_r11_leaf #(.A(1)) v(.x(x), .y(y1));
assign a = u.a.s.t ^ y0 ^ u.a.b.s.t; assign b = v.a.s.t ^ y1 ^ x;
endmodule

// A generate block in one arm and an instance of the same name in the other:
// the path reads the one that is selected.
module scope_r12_inner(input logic [7:0] x, output logic [7:0] y); logic [7:0] d; assign d = x + 5; assign y = d; endmodule
module scope_r12_leaf #(parameter USE = 0)(input logic [7:0] x, output logic [7:0] y, q);
if (USE) begin : g if (1) begin : core logic [7:0] d; assign d = x + 2; assign y = d; end end
else begin : g scope_r12_inner core(.x(x), .y(y)); end
assign q = g.core.d;
endmodule
module scope_r12(input logic [7:0] x, output logic [7:0] a, b);
logic [7:0] y0, y1, q0, q1;
scope_r12_leaf #(.USE(0)) u(.x(x), .y(y0), .q(q0));
scope_r12_leaf #(.USE(1)) v(.x(x), .y(y1), .q(q1));
assign a = y0 ^ q0 ^ x; assign b = y1 ^ q1 ^ (x+1);
endmodule

module scope_blocks (input logic [7:0] x, output logic [975:0] q);
    scope_c1 u0 (.x(x), .q(q[7:0]));
    assign q[15:8] = 8'd0;
    scope_c2 u1 (.x(x), .q(q[23:16]));
    assign q[31:24] = 8'd0;
    scope_c3 u2 (.x(x), .q(q[39:32]));
    assign q[47:40] = 8'd0;
    scope_c4 u3 (.x(x), .q(q[55:48]));
    assign q[63:56] = 8'd0;
    scope_c5 u4 (.x(x), .q(q[71:64]));
    assign q[79:72] = 8'd0;
    scope_c6 u5 (.x(x), .q(q[87:80]));
    assign q[95:88] = 8'd0;
    scope_c7 u6 (.x(x), .q(q[103:96]));
    assign q[111:104] = 8'd0;
    scope_c8 u7 (.x(x), .q(q[119:112]));
    assign q[127:120] = 8'd0;
    scope_c10 u8 (.x(x), .q(q[135:128]));
    assign q[143:136] = 8'd0;
    scope_c11 u9 (.x(x), .q(q[151:144]));
    assign q[159:152] = 8'd0;
    scope_c12 u10 (.x(x), .q(q[167:160]));
    assign q[175:168] = 8'd0;
    scope_c13 u11 (.x(x), .q(q[183:176]));
    assign q[191:184] = 8'd0;
    scope_g1 u12 (.x(x), .q(q[199:192]));
    assign q[207:200] = 8'd0;
    scope_g2 u13 (.x(x), .q(q[215:208]));
    assign q[223:216] = 8'd0;
    scope_g3 u14 (.x(x), .q(q[231:224]));
    assign q[239:232] = 8'd0;
    scope_g4 u15 (.x(x), .q(q[247:240]));
    assign q[255:248] = 8'd0;
    scope_g5 u16 (.x(x), .q(q[263:256]));
    assign q[271:264] = 8'd0;
    scope_g6 u17 (.x(x), .q(q[279:272]));
    assign q[287:280] = 8'd0;
    scope_g7 u18 (.x(x), .q(q[295:288]));
    assign q[303:296] = 8'd0;
    scope_g8 u19 (.x(x), .q(q[311:304]));
    assign q[319:312] = 8'd0;
    scope_g9 u20 (.x(x), .q(q[327:320]));
    assign q[335:328] = 8'd0;
    scope_g10 u21 (.x(x), .q(q[343:336]));
    assign q[351:344] = 8'd0;
    scope_g11 u22 (.x(x), .q(q[359:352]));
    assign q[367:360] = 8'd0;
    scope_g12 u23 (.x(x), .q(q[375:368]));
    assign q[383:376] = 8'd0;
    scope_g13 u24 (.x(x), .q(q[391:384]));
    assign q[399:392] = 8'd0;
    scope_g14 u25 (.x(x), .q(q[407:400]));
    assign q[415:408] = 8'd0;
    scope_g15 u26 (.x(x), .q(q[423:416]));
    assign q[431:424] = 8'd0;
    scope_l1 u27 (.x(x), .a(q[439:432]), .b(q[447:440]));
    scope_l2 u28 (.x(x), .a(q[455:448]), .b(q[463:456]));
    scope_l3 u29 (.x(x), .a(q[471:464]), .b(q[479:472]));
    scope_l4 u30 (.x(x), .a(q[487:480]), .b(q[495:488]));
    scope_l5 u31 (.x(x), .a(q[503:496]), .b(q[511:504]));
    scope_l6 u32 (.x(x), .a(q[519:512]), .b(q[527:520]));
    scope_e1 u33 (.x(x), .a(q[535:528]), .b(q[543:536]));
    scope_i1 u34 (.x(x), .a(q[551:544]), .b(q[559:552]));
    scope_i2 u35 (.x(x), .a(q[567:560]), .b(q[575:568]));
    scope_i3 u36 (.x(x), .a(q[583:576]), .b(q[591:584]));
    scope_i5 u37 (.x(x), .a(q[599:592]), .b(q[607:600]));
    scope_i6 u38 (.x(x), .a(q[615:608]), .b(q[623:616]));
    scope_i7 u39 (.x(x), .a(q[631:624]), .b(q[639:632]));
    scope_i10 u40 (.x(x), .a(q[647:640]), .b(q[655:648]));
    scope_i11 u41 (.x(x), .a(q[663:656]), .b(q[671:664]));
    scope_n1 u42 (.x(x), .a(q[679:672]), .b(q[687:680]));
    scope_n2 u43 (.x(x), .a(q[695:688]), .b(q[703:696]));
    scope_n3 u44 (.x(x), .a(q[711:704]), .b(q[719:712]));
    scope_n4 u45 (.x(x), .a(q[727:720]), .b(q[735:728]));
    scope_n5 u46 (.x(x), .a(q[743:736]), .b(q[751:744]));
    scope_n6 u47 (.x(x), .a(q[759:752]), .b(q[767:760]));
    scope_n7 u48 (.x(x), .a(q[775:768]), .b(q[783:776]));
    scope_r1 u49 (.x(x), .a(q[791:784]), .b(q[799:792]));
    scope_r2 u50 (.x(x), .a(q[807:800]), .b(q[815:808]));
    scope_r3 u51 (.x(x), .a(q[823:816]), .b(q[831:824]));
    scope_r4 u52 (.x(x), .a(q[839:832]), .b(q[847:840]));
    scope_r5 u53 (.x(x), .a(q[855:848]), .b(q[863:856]));
    scope_r6 u54 (.x(x), .a(q[871:864]), .b(q[879:872]));
    scope_r7 u55 (.x(x), .a(q[887:880]), .b(q[895:888]));
    scope_r8 u56 (.x(x), .a(q[903:896]), .b(q[911:904]));
    scope_r9 u57 (.x(x), .a(q[919:912]), .b(q[927:920]));
    scope_r10 u58 (.x(x), .a(q[935:928]), .b(q[943:936]));
    scope_r11 u59 (.x(x), .a(q[951:944]), .b(q[959:952]));
    scope_r12 u60 (.x(x), .a(q[967:960]), .b(q[975:968]));
endmodule
