module loop_unrolling_index_written0(input logic [7:0] v, output logic [7:0] a,
                                     output logic [7:0] b, output logic [7:0] c,
                                     output logic [7:0] d, output logic [7:0] f,
                                     output logic [7:0] g, output logic [3:0] h,
                                     output logic [7:0] acc, output logic [3:0] e,
                                     output logic [7:0] r, output logic [1:0] t,
                                     output integer u);
   integer i, j, k, l, n, o, p, q, m, w;
   struct packed {
      logic [7:0] w;
   } st;

   task automatic skip(output integer x);
      x = 6;
   endtask

   task automatic bump();
      l = l + 1;
   endtask

   task jump;
      output integer x;
      begin
         x = 7;
      end
   endtask

   function automatic integer trg(input integer n);
      integer z;
      begin
         trg = 0;
         for (z = 0; z < 2; z = z + 1)
           if (n > 0)
             trg = trg + trg(n - 1) + 1;
      end
   endfunction

   function automatic logic pick(input logic [7:0] s, input integer x);
      pick = s[x];
   endfunction

   always_comb begin
      a = 0;
      for (i = 0; i < 8; i++) begin
         a[i] = v[i];
         if (v[i]) i++;
      end
   end

   always_comb begin
      b = 0;
      for (j = 0; j < 8; j = j + 1) begin
         b[j] = 1'b1;
         for (j = j; j < 8; j = j + 1)
           if (v[j]) break;
      end
   end

   always_comb begin
      c = 0;
      for (k = 0; k < 8; k = k + 1) begin
         c[k] = v[k];
         if (v[k]) skip(k);
      end
   end

   always_comb begin
      d = 0;
      for (l = 0; l < 8; l = l + 1) begin
         d[l] = v[l];
         if (v[l]) bump();
      end
   end

   always_comb begin
      f = 0;
      for (n = 0; n < 8; n = n + 1)
        f[n] = pick(v, n);
   end

   always_comb begin
      g = 0;
      for (o = 0; o < 8; o = o + 1) begin
         g[o] = v[o];
         if (v[o]) jump(o);
      end
   end

   always_comb begin
      h = 0;
      for (p = 0; p < 4; p = p + 1)
        h[p] = ext(p + 1);
   end

   always_comb begin
      acc = 0;
      for (q = 0; q < 2; q = q + 1)
        for (q = 0; q < 3; q = q + 1)
          acc = acc + v[q];
   end

   always_comb begin
      e = 0;
      for (m = 0; m < 2; m = m + 1) begin : blk
         automatic integer m = 1;
         e[m] = v[m];
      end
   end

   always_comb begin
      r = 0;
      for (w = 0; w < 2; w = w + 1) begin
         r[w] = v[w];
         st.w = v;
      end
   end

   assign u = trg(2);

   for (genvar g = 0; g < 2; g++) begin : gb
      always_comb t[g] = ext(g);
   end
endmodule
