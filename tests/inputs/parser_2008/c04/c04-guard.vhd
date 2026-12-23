entity e is


end;
architecture rtl of e is

begin
b: block(cond) is signal local : bit; begin q <= guarded local; end block b;
end;
