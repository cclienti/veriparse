module index_gen (input logic clk, input logic rst_n, input logic v, input logic [3:0] sel,
                  output logic [2:0] a, output logic [2:0] b);

   for (genvar g = 0; g < 2; g++) begin : gen
      int i;
      logic [2:0] pick;

      (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
      initial begin
         pick <= '0;
         forever begin
            for (i = 0; i < 4; i++) begin
               do @(posedge clk); while (!v);
               if (sel[i ^ g]) break;
            end
            pick <= 3'(i);
         end
      end
   end

   assign a = gen[0].pick;
   assign b = gen[1].pick;

endmodule
