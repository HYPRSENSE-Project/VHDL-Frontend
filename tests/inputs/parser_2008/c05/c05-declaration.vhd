entity e is

end entity e;
architecture rtl of e is

begin
g: if cond generate signal local : bit; begin q <= local; end generate;
end architecture rtl;
