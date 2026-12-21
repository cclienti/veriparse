module loop_unrolling_index_after2(input [7:0] v, input [7:0] w, output reg [7:0] o);
   integer i;
   always @(*) begin
      o = 0;
      for (i = 0; i < 8; i = i + 1)
        if (v[i])
          break;
      for (i = i + 1; i < 8; i = i + 1)
        o[i] = w[i];
   end
endmodule
