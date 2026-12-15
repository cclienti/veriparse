// A constant handed down through the formals of nested tasks is the same
// constant in the source and in the lowered machine, at every width it
// crosses, beside a formal that stays a register. The count_line
// convention: inputs skewed one cycle into the lowered machine, reference
// outputs compared through one posedge stage, $fatal on divergence — the
// exit status is the verdict.
module tb_task_const;
   logic clk = 0, rst_n = 0;
   logic v = 0, v_q = 0;
   logic [7:0] d = 8'd0, d_q = 8'd0;
   logic flag_b, flag_l;
   logic [15:0] r_b, r_l;
   logic [7:0] o_b, o_l, p_b, p_l;
   logic flag_b_q = 0;
   logic [15:0] r_b_q = '0;
   logic [7:0] o_b_q = '0, p_b_q = '0;
   int checked = 0;

   always #5 clk = ~clk;

   task_const u_beh (.clk(clk), .rst_n(rst_n), .v(v), .d(d),
                     .flag(flag_b), .r(r_b), .o(o_b), .p(p_b));
   task_const_lowered u_low (.clk(clk), .rst_n(rst_n), .v(v_q), .d(d_q),
                             .flag(flag_l), .r(r_l), .o(o_l), .p(p_l));

   always @(posedge clk) begin
      v_q      <= v;
      d_q      <= d;
      flag_b_q <= flag_b;
      r_b_q    <= r_b;
      o_b_q    <= o_b;
      p_b_q    <= p_b;
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int n = 0; n < 4000; n++) begin
         @(posedge clk);
         if (flag_l !== flag_b_q || r_l !== r_b_q || o_l !== o_b_q || p_l !== p_b_q)
            $fatal(1, "DIVERGED t=%0t  flag fsm=%b ref=%b  r fsm=%h ref=%h  o fsm=%h ref=%h  p fsm=%h ref=%h",
                   $time, flag_l, flag_b_q, r_l, r_b_q, o_l, o_b_q, p_l, p_b_q);
         checked++;
         v <= (n % 3) != 0 || (n % 7) == 0;
         d <= 8'(n * 11 + 1);
      end
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
