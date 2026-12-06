// A loop variable declared in the for header (IEEE 1800-2017 A.6.8
// for_variable_declaration, A.4.2 genvar_initialization), next to loops over
// a variable declared outside.
module sv_for_decl0 #(parameter int N = 4)
   (input logic [N-1:0] a, input logic [3:0] n, output logic [N-1:0] y, output logic [7:0] s);
   integer j;
   genvar g;

   for (genvar i = 0; i < N; i++) begin : gen_a
      assign y[i] = ~a[i];
   end

   for (g = 0; g < N; g++) begin : gen_b
      wire t = a[g];
   end

   always_comb begin
      s = '0;
      for (int i = 0; i < n; i++) s = s + 8'd1;
      for (integer k = 0; k < N; k = k + 1) s = s + 8'd2;
      for (j = 0; j < N; j = j + 1) s = s + 8'd3;
   end
endmodule
