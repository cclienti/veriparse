module index_line (input logic clk, input logic rst_n, input logic v, input logic last,
                   input logic stop, output logic [2:0] seen, output logic [2:0] count,
                   output logic [2:0] hit, output logic done);

   int i, j, k;

   task automatic scan();
      for (k = 0; k < 4; k++) begin
         @(posedge clk);
         if (stop) break;
      end
   endtask

   (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
   initial begin
      seen  <= '0;
      count <= '0;
      hit   <= '0;
      done  <= 1'b0;
      forever begin
         for (i = 0; i < 4; i++) begin
            do @(posedge clk); while (!v);
            if (last) break;
         end
         seen <= 3'(i);
         for (j = 0; j < 6; j = j + 2)
            @(posedge clk);
         @(posedge clk);
         count <= 3'(j);
         scan();
         hit  <= 3'(k);
         done <= 1'b1;
         @(posedge clk);
         done <= 1'b0;
      end
   end

endmodule
