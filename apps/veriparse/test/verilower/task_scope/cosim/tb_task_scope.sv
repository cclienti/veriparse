// A task called from another one reads the signals of the module, in its
// body and in its default argument values, whatever the calling task names
// its formals and locals. The count_line convention: inputs skewed one
// cycle into the lowered machine, reference outputs compared through one
// posedge stage, $fatal on divergence — the exit status is the verdict.
module tb_task_scope;
   logic clk = 0, rst_n = 0;
   logic [7:0] data = 8'd0, data_q = 8'd0;
   logic [7:0] x = 8'd0, x_q = 8'd0;
   logic [7:0] i = 8'd0, i_q = 8'd0;
   logic [7:0] q_b, q_l, p_b, p_l, r_b, r_l, s_b, s_l;
   logic [31:0] ref_q = '0;
   int checked = 0;

   always #5 clk = ~clk;

   task_scope u_beh (.clk(clk), .rst_n(rst_n), .data(data), .x(x), .i(i),
                     .q(q_b), .p(p_b), .r(r_b), .s(s_b));
   task_scope_lowered u_low (.clk(clk), .rst_n(rst_n), .data(data_q), .x(x_q), .i(i_q),
                             .q(q_l), .p(p_l), .r(r_l), .s(s_l));

   always @(posedge clk) begin
      data_q <= data;
      x_q    <= x;
      i_q    <= i;
      ref_q  <= {q_b, p_b, r_b, s_b};
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int n = 0; n < 4000; n++) begin
         @(posedge clk);
         if ({q_l, p_l, r_l, s_l} !== ref_q)
            $fatal(1, "DIVERGED t=%0t  {q,p,r,s} fsm=%h ref=%h", $time,
                   {q_l, p_l, r_l, s_l}, ref_q);
         checked++;
         data <= 8'(n * 11 + 1);
         x    <= 8'(n * 7 + 3);
         i    <= 8'(n * 5 + 2);
      end
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
