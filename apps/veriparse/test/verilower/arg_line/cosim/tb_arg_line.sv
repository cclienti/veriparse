// The copy-in differential proof: an actual takes its formal's width and
// sign at the call (IEEE 1800-2017 §13.5), whether it is a literal, an
// expression of an unrolled loop index or a signal, and whether the body
// reads it before or after its first wait. The count_line convention:
// inputs skewed one cycle into the lowered machine, reference outputs
// compared through one posedge stage, $fatal on divergence — the exit
// status is the verdict.
module tb_arg_line;
   logic clk = 0, rst_n = 0;
   logic v = 0, v_q = 0;
   logic signed [3:0] sx = 4'sd5, sx_q = 4'sd5;
   logic [11:0] wx = 12'h9a3, wx_q = 12'h9a3;
   logic [7:0] a = 8'd7, a_q = 8'd7;
   logic [7:0] b = 8'd9, b_q = 8'd9;
   logic [15:0] r_b, r_l, s_b, s_l;
   logic [8:0] t_b, t_l;
   logic u_b, u_l, last_b, last_l;
   logic [15:0] r_b_q = '0, s_b_q = '0;
   logic [8:0] t_b_q = '0;
   logic u_b_q = 0, last_b_q = 0;
   int checked = 0;

   always #5 clk = ~clk;

   arg_line u_beh (.clk(clk), .rst_n(rst_n), .v(v), .sx(sx), .wx(wx), .a(a), .b(b),
                   .r(r_b), .s(s_b), .t(t_b), .u(u_b), .last(last_b));
   arg_line_lowered u_low (.clk(clk), .rst_n(rst_n), .v(v_q), .sx(sx_q), .wx(wx_q),
                           .a(a_q), .b(b_q),
                           .r(r_l), .s(s_l), .t(t_l), .u(u_l), .last(last_l));

   always @(posedge clk) begin
      v_q      <= v;
      sx_q     <= sx;
      wx_q     <= wx;
      a_q      <= a;
      b_q      <= b;
      r_b_q    <= r_b;
      s_b_q    <= s_b;
      t_b_q    <= t_b;
      u_b_q    <= u_b;
      last_b_q <= last_b;
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int k = 0; k < 2000; k++) begin
         @(posedge clk);
         if (r_l !== r_b_q || s_l !== s_b_q || t_l !== t_b_q || u_l !== u_b_q ||
             last_l !== last_b_q)
            $fatal(1, "DIVERGED t=%0t  r fsm=%h ref=%h  s fsm=%h ref=%h  t fsm=%h ref=%h  u fsm=%b ref=%b  last fsm=%b ref=%b",
                   $time, r_l, r_b_q, s_l, s_b_q, t_l, t_b_q, u_l, u_b_q, last_l, last_b_q);
         checked++;
         v  <= (k % 3) != 1;
         sx <= 4'(k * 7 + 3);
         wx <= 12'(k * 211 + 17);
         a  <= 8'(k * 13 + 5);
         b  <= ((k % 5) == 0) ? 8'(k * 13 + 5) : 8'(k * 29 + 1);
      end
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
