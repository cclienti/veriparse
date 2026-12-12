module constant_functions
  (output wire [31:0] w_static, w_body, w_cond, w_logical, w_state, w_deep);

  // Static, with a variable of its own.
  function integer clog2(input integer v);
    integer i;
    begin
      clog2 = 0;
      for (i = v - 1; i > 0; i = i >> 1) clog2 = clog2 + 1;
    end
  endfunction

  // Static, arguments declared in the body.
  function [7:0] square;
    input [7:0] d;
    reg [15:0] wide;
    begin
      wide = d * d;
      square = wide[7:0];
    end
  endfunction

  // A recursion that ends on the conditional operator.
  function automatic integer lg(input integer v);
    begin lg = (v <= 1) ? 0 : 1 + lg(v >> 1); end
  endfunction

  // A recursion that ends on a logical operator.
  function automatic integer pow2(input integer v);
    begin pow2 = (v == 1) || (v % 2 == 0 && pow2(v / 2)); end
  endfunction

  // Static, reads what an earlier call left.
  function integer acc(input integer v);
    integer t;
    begin t = t + v; acc = t; end
  endfunction

  // A recursion without an end.
  function automatic integer deep(input integer v);
    begin deep = 1 + deep(v + 1); end
  endfunction

  localparam P_STATIC = clog2(9);
  localparam P_BODY = square(8'd7);
  localparam P_COND = lg(1000);
  localparam P_LOGICAL = pow2(64);

  assign w_static = P_STATIC;
  assign w_body = P_BODY;
  assign w_cond = P_COND;
  assign w_logical = P_LOGICAL;
  assign w_state = acc(2);
  assign w_deep = deep(0);

endmodule
