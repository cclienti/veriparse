// The type of a local of a task reads an argument: the sizes are those of
// the declared argument, not of the value passed nor of a module signal of
// that name. The task_scope convention: inputs skewed one cycle into the
// lowered machine, $fatal on divergence.
module tb_task_types;
   logic clk = 0, rst_n = 0;
   logic [7:0] data = 8'd0, data_q = 8'd0;
   logic [7:0] x = 8'd0, x_q = 8'd0;
   logic [7:0] q_b, q_l, r_b, r_l, s_b, s_l;
   logic [23:0] ref_q = '0;
   int checked = 0;

   always #5 clk = ~clk;

   task_types u_beh (.clk(clk), .rst_n(rst_n), .data(data), .x(x),
                     .q(q_b), .r(r_b), .s(s_b));
   task_types_lowered u_low (.clk(clk), .rst_n(rst_n), .data(data_q), .x(x_q),
                             .q(q_l), .r(r_l), .s(s_l));

   always @(posedge clk) begin
      data_q <= data;
      x_q    <= x;
      ref_q  <= {q_b, r_b, s_b};
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int n = 0; n < 4000; n++) begin
         @(posedge clk);
         if ({q_l, r_l, s_l} !== ref_q)
            $fatal(1, "DIVERGED t=%0t  {q,r,s} fsm=%h ref=%h", $time,
                   {q_l, r_l, s_l}, ref_q);
         checked++;
         data <= 8'(n * 11 + 1);
         x    <= 8'(n * 7 + 3);
      end
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
