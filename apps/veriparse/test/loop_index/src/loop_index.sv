// The index of a for loop declared outside it: what each unrolled loop
// leaves in it, and the loops whose body assigns it, which stay as written.
module loop_index (input logic [15:0] v, output logic [2:0] first, output logic [11:0] inner,
                   output logic [7:0] after, output logic [5:0] gen, output logic [7:0] skip_a,
                   output logic [7:0] reuse, output logic [7:0] out_arg,
                   output logic [7:0] task_body, output logic [3:0] shadow,
                   output logic [7:0] restep, output logic [7:0] old_out);
   integer i, j, k, p, q, r, s, t, u, w, x;

   task automatic jump(output integer x);
      x = 7;
   endtask

   task leap;
      output integer y;
      begin
         y = 7;
      end
   endtask

   task automatic bump();
      t = t + 1;
   endtask

   // The value a break leaves, or the end value.
   always_comb begin
      for (i = 0; i < 4; i++)
         if (v[i]) break;
      first = 3'(i);
   end

   // An inner index read in each iteration of the outer loop.
   always_comb begin
      inner = '0;
      for (j = 0; j < 4; j++) begin
         for (k = 0; k < 4; k++)
            if (v[4*j + k]) break;
         inner[3*j +: 3] = 3'(k);
      end
   end

   // A later loop starts where the first one stopped.
   always_comb begin
      after = '0;
      for (p = 0; p < 8; p++)
         if (v[p]) break;
      for (p = p + 1; p < 8; p++)
         after[p] = v[p + 8];
   end

   // One index in each copy of a generate loop.
   for (genvar g = 0; g < 2; g++) begin : copy
      integer m;
      always_comb begin
         for (m = 0; m < 4; m++)
            if (v[m ^ g]) break;
         gen[3*g +: 3] = 3'(m);
      end
   end

   // The body assigns the index.
   always_comb begin
      skip_a = '0;
      for (q = 0; q < 8; q++) begin
         skip_a[q] = v[q];
         if (v[q]) q++;
      end
   end

   // An inner loop on the same index.
   always_comb begin
      reuse = '0;
      for (r = 0; r < 8; r++) begin
         reuse[r] = 1'b1;
         for (r = r; r < 8; r++)
            if (v[r]) break;
      end
   end

   // A task output takes the index.
   always_comb begin
      out_arg = '0;
      for (s = 0; s < 8; s++) begin
         out_arg[s] = v[s];
         if (v[s + 8]) jump(s);
      end
   end

   // A task assigns the index in its body.
   always_comb begin
      task_body = '0;
      for (t = 0; t < 8; t++) begin
         task_body[t] = v[t];
         if (v[t + 8]) bump();
      end
   end

   // An inner loop declares its own index of the same name.
   always_comb begin
      shadow = '0;
      for (u = 0; u < 2; u++)
         for (int u = 0; u < 2; u++)
            shadow[2*u +: 2] = shadow[2*u +: 2] + 2'(v[u]);
   end

   // An inner loop steps the outer index again: its end value ends the
   // outer loop.
   always_comb begin
      restep = '0;
      for (w = 0; w < 2; w++)
         for (w = 0; w < 3; w++)
            restep = restep + 8'(v[w + 4]);
   end

   // A task output declared in the Verilog style takes the index.
   always_comb begin
      old_out = '0;
      for (x = 0; x < 8; x++) begin
         old_out[x] = v[x];
         if (v[x + 8]) leap(x);
      end
   end

endmodule
