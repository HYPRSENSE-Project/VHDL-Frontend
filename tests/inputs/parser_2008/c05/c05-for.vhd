entity e is

end entity e;
architecture rtl of e is

begin
g: for i in 0 to 1 generate q <= a; end generate;
end architecture rtl;
