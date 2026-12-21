// Every value of v through the source and its flattened design: the
// outputs must match. Divergence exits through $fatal.
module tb_loop_index;
   logic [15:0] v;
   logic [2:0] first_s, first_f;
   logic [11:0] inner_s, inner_f;
   logic [7:0] after_s, after_f, skip_s, skip_f, reuse_s, reuse_f, out_s, out_f, body_s, body_f;
   logic [5:0] gen_s, gen_f;
   logic [3:0] shadow_s, shadow_f;
   logic [7:0] restep_s, restep_f, old_s, old_f;

   loop_index u_src (.v(v), .first(first_s), .inner(inner_s), .after(after_s), .gen(gen_s),
                     .skip_a(skip_s), .reuse(reuse_s), .out_arg(out_s), .task_body(body_s),
                     .shadow(shadow_s), .restep(restep_s), .old_out(old_s));
   loop_index_flat u_flat (.v(v), .first(first_f), .inner(inner_f), .after(after_f),
                           .gen(gen_f), .skip_a(skip_f), .reuse(reuse_f), .out_arg(out_f),
                           .task_body(body_f), .shadow(shadow_f), .restep(restep_f),
                           .old_out(old_f));

   initial begin
      for (int n = 0; n < 65536; n++) begin
         v = 16'(n);
         #1;
         if ({first_s, inner_s, after_s, gen_s, skip_s, reuse_s, out_s, body_s, shadow_s,
              restep_s, old_s} !==
             {first_f, inner_f, after_f, gen_f, skip_f, reuse_f, out_f, body_f, shadow_f,
              restep_f, old_f})
            $fatal(1, "DIVERGED v=%h", v);
      end
      $display("EQUIVALENT checked=65536");
      $finish;
   end
endmodule
