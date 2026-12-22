entity e is

end entity e;
architecture rtl of e is

begin
g: if yes: cond generate q <= a; else no: generate q <= b; end generate g;
end architecture rtl;
