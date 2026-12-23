entity e is


end;
architecture rtl of e is
type packet is record data : bit_vector; tag : bit_vector; end record; subtype p is packet(data(7 downto 0),tag(1 downto 0));
begin

end;
