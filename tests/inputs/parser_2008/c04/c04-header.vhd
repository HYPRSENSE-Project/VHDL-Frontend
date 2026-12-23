entity e is


end;
architecture rtl of e is

begin
b: block generic(n : integer); generic map(2); port(a : in bit); port map(s); begin end block;
end;
