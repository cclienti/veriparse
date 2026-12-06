// A block name declared twice in one scope (IEEE 1800-2017 3.13): once among
// the items of the module, once among the statements of a block. The same
// name in two different blocks is legal.
module output_check_block_twice0 (input logic [1:0] a, output logic [1:0] y,
                                  output logic [1:0] z);
  always_comb begin : pb
    y[0] = ~a[0];
  end
  always_comb begin : pb
    y[1] = ~a[1];
  end
  always_comb begin : outer0
    begin : inner
      z[0] = a[0];
    end
    begin : inner
      z[1] = a[1];
    end
  end
  always_comb begin : outer1
    begin : inner
    end
  end
endmodule
