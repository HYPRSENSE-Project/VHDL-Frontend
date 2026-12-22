entity e is

end entity e;
architecture rtl of e is
type a is array(natural range <>) of bit;
type m is array(0 to 1, 0 to 2) of bit;
type r is record x : bit; y : a(0 to 3); end record;
subtype nibble is a(3 downto 0);
begin

end architecture rtl;
