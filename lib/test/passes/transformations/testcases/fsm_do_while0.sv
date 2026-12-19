// A do-while becomes a forever whose lap ends with the test, the test in
// the if so that an X condition leaves the loop; a continue of the loop
// goes to the test, one of an inner loop stays that loop's, and a rolled
// loop in the body is lowered too.
module fsm_do_while0(input logic clk, input logic beat, input logic skip,
                     input logic [3:0] len, output logic [3:0] n);
  (* veriparse_fsm *)
  initial begin
    n <= 4'd0;
    @(posedge clk);
    forever begin
      do @(posedge clk); while (!beat);
      do begin
        n <= n + 4'd1;
        (* veriparse_no_unroll *)
        repeat (len) @(posedge clk);
        if (skip) continue;
        do begin
          @(posedge clk);
          if (beat) continue;
        end while (skip);
      end while (n < 4'd5);
    end
  end
endmodule
