// The index of an unrolled loop, declared in the module, read after the
// loop (IEEE 1800-2017 §12.7.1, ADR-0014 §7.2): seen takes the iteration
// a break leaves or the value that ends the loop, count the end value of a
// loop with no break read past a later wait, hit the index of a loop in a
// task, read after the call. v, last and stop cycle with periods 3, 7 and
// 5, so every break position and the full run are taken.
//
// The reference starts at time zero regardless of reset, so it leads the
// machine by the one-cycle hold: its outputs are compared through
// one-cycle delay registers, and the lowered machine reads the inputs
// through one-cycle delay registers so both see the same value at the same
// step. Divergence exits through $fatal: the exit status is the verdict.
module tb_index_line;
   logic clk = 0, rst_n = 0;
   logic v = 0, last = 0, stop = 0;
   logic v_q = 0, last_q = 0, stop_q = 0;
   logic [2:0] seen_b, seen_l, count_b, count_l, hit_b, hit_l;
   logic done_b, done_l;
   logic [2:0] seen_b_q = 0, count_b_q = 0, hit_b_q = 0;
   logic done_b_q = 0;
   int checked = 0;
   int frames = 0;

   always #5 clk = ~clk;

   index_line u_beh (.clk(clk), .rst_n(rst_n), .v(v), .last(last), .stop(stop),
                     .seen(seen_b), .count(count_b), .hit(hit_b), .done(done_b));
   index_line_lowered u_low (.clk(clk), .rst_n(rst_n), .v(v_q), .last(last_q), .stop(stop_q),
                             .seen(seen_l), .count(count_l), .hit(hit_l), .done(done_l));

   always @(posedge clk) begin
      v_q       <= v;
      last_q    <= last;
      stop_q    <= stop;
      seen_b_q  <= seen_b;
      count_b_q <= count_b;
      hit_b_q   <= hit_b;
      done_b_q  <= done_b;
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int n = 0; n < 400; n++) begin
         @(posedge clk);
         if(seen_l !== seen_b_q || count_l !== count_b_q || hit_l !== hit_b_q ||
            done_l !== done_b_q)
            $fatal(1, "DIVERGED t=%0t  seen fsm=%0d ref=%0d  count fsm=%0d ref=%0d  hit fsm=%0d ref=%0d  done fsm=%b ref=%b",
                   $time, seen_l, seen_b_q, count_l, count_b_q, hit_l, hit_b_q, done_l,
                   done_b_q);
         checked++;
         if (done_l) frames++;
         v    <= (n % 3) != 0;
         last <= (n % 7) == 3;
         stop <= (n % 5) == 2;
      end
      if (frames < 10)
         $fatal(1, "only %0d frames completed", frames);
      $display("EQUIVALENT checked=%0d frames=%0d", checked, frames);
      $finish;
   end
endmodule
