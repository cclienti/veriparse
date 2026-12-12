// Any statement directly in the body of a task and of a function, with no
// begin-end around it (IEEE 1800-2017 A.2.6, A.2.7).
module sv_subroutine_body0 (input logic clk, input logic [3:0] a, output logic [3:0] y,
                            output logic [3:0] z);
  task automatic send(input logic [3:0] d);
    logic [3:0] tmp;
    tmp = d;
    y <= tmp;
    @(posedge clk);
    @(posedge clk) y <= '0;
    repeat (2) @(posedge clk);
    wait (a == 4'd0);
    #1;
    forever @(posedge clk) if (a == 4'd1) return;
  endtask
  task automatic pick(input logic [3:0] d);
    (* full_case *) case (d)
      4'd0: y <= 4'd1;
      default: y <= d;
    endcase
    unique case (d)
      4'd0: y <= 4'd1;
      default: ;
    endcase
    priority case (d)
      4'd0: y <= 4'd1;
      default: ;
    endcase
    fork
      y <= d;
    join
    fork : both
      y <= d;
    join
    y++;
  endtask
  function automatic logic [3:0] f(input logic [3:0] x);
    logic [3:0] r;
    r = x;
    repeat (2) r = r + 4'd1;
    unique case (x)
      4'd0: r = 4'd1;
      default: ;
    endcase
    return r;
  endfunction
  function automatic void g(input logic [3:0] x);
    y = x;
  endfunction
  assign z = f(a);
endmodule
