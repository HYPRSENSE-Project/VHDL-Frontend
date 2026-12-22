entity e is end;
architecture rtl of e is

begin
g: for i in 0 to 1 generate begin q <= a; end; end generate;
end architecture;
