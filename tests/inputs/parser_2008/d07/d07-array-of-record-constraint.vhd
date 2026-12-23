entity e is


end;
architecture rtl of e is
type r is record d : bit_vector; end record; type a is array(natural range <>) of r; subtype p is a(0 to 2)(d(3 downto 0));
begin

end;
