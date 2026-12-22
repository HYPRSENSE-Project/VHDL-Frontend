entity e is

end entity e;
architecture rtl of e is

begin
g: if cond generate q <= a; elsif other generate q <= b; else generate q <= c; end generate;
end architecture rtl;
