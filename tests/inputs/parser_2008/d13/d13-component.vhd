entity e is


end;
architecture rtl of e is
component child is generic(n : integer := 2); port(a : in bit; b : out bit); end component child;
begin

end;
