entity e is

end entity e;
architecture rtl of e is
type a is array(natural range <>) of bit_vector;
subtype m is a(0 to 1)(3 downto 0);
begin

end architecture rtl;
