entity e is end;
architecture rtl of e is

begin
g: if cond generate h: for i in 0 to 1 generate q <= a; end generate; end generate;
end architecture;
